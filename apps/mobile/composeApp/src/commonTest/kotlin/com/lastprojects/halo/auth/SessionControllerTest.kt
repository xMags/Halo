package com.lastprojects.halo.auth

import kotlinx.coroutines.async
import kotlinx.coroutines.awaitAll
import kotlinx.coroutines.test.runTest
import com.lastprojects.halo.device.PlatformDeviceStore
import com.lastprojects.halo.sync.FakeStore
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

class SessionControllerTest {

    private val now = 1_000_000_000_000L
    private val clock = EpochClock { now }

    @Test
    fun restoreWithoutAPersistedSessionIsSignedOut() = runTest {
        val controller = SessionController(InMemorySecureStorage(), NoNetworkGateway(), clock, backgroundScope)

        controller.restore()

        assertEquals(SessionState.SignedOut, controller.state.value)
    }

    @Test
    fun restoreBootsAPersistedSessionWithoutTheNetwork() = runTest {
        val storage = InMemorySecureStorage()
        storage.write(
            AuthStorageKeys.LocalSession,
            """{"serverUrl":"https://halo.local","token":"t1","expiresAt":${now + 1_000_000}}""",
        )
        // NoNetworkGateway throws on any call, so reaching SignedIn proves the
        // offline-boot property rather than assuming it.
        val controller = SessionController(storage, NoNetworkGateway(), clock, backgroundScope)

        controller.restore()

        assertEquals(SessionState.SignedIn(SessionKind.Local, "https://halo.local"), controller.state.value)
    }

    @Test
    fun signInPersistsTheSessionAndTheServerUrl() = runTest {
        val storage = InMemorySecureStorage()
        val gateway = LoginGateway(IssuedToken("issued-token", now + 1_000_000))
        val controller = SessionController(storage, gateway, clock, backgroundScope)
        controller.restore()

        controller.signIn("https://halo.local", "testuser", "hunter22")

        assertEquals(SessionState.SignedIn(SessionKind.Local, "https://halo.local"), controller.state.value)
        assertNotNull(storage.read(AuthStorageKeys.LocalSession))
        assertEquals("https://halo.local", storage.read(AuthStorageKeys.ServerUrl))
        assertEquals("issued-token", controller.tokenProvider.accessToken())
    }

    @Test
    fun aDeviceSignInIsKeptLikeTheSignInItStandsFor() = runTest {
        val storage = InMemorySecureStorage()
        val controller = SessionController(storage, NoNetworkGateway(), clock, backgroundScope)
        controller.restore()

        controller.establishDeviceSession("https://halo.local", DeviceSession.Local("device-token", now + 1_000_000))

        assertEquals(SessionState.SignedIn(SessionKind.Local, "https://halo.local"), controller.state.value)
        assertEquals("device-token", controller.tokenProvider.accessToken())
        assertEquals("https://halo.local", storage.read(AuthStorageKeys.ServerUrl))
        // And it comes back after a relaunch, with no network.
        val relaunched = SessionController(storage, NoNetworkGateway(), clock, backgroundScope)
        relaunched.restore()
        assertEquals(SessionState.SignedIn(SessionKind.Local, "https://halo.local"), relaunched.state.value)

        val addonStorage = InMemorySecureStorage()
        val addonController = SessionController(addonStorage, NoNetworkGateway(), clock, backgroundScope)
        addonController.restore()
        addonController.establishDeviceSession(
            "https://halo.example",
            DeviceSession.Addon("example", AddonSignedIn("addon-token", mapOf("refresh" to "r"))),
        )
        assertEquals(SessionState.SignedIn(SessionKind.Addon, "https://halo.example"), addonController.state.value)
        assertEquals("addon-token", addonController.tokenProvider.accessToken())

        // An OIDC session is handed to the platform's OIDC owner, which keeps its tokens.
        val oidcController = SessionController(InMemorySecureStorage(), NoNetworkGateway(), clock, backgroundScope)
        oidcController.restore()
        var kept = 0
        oidcController.establishDeviceSession("https://media.example/halo", DeviceSession.Oidc { kept += 1 })
        assertEquals(1, kept)
        assertEquals(SessionState.SignedIn(SessionKind.Oidc, "https://media.example/halo"), oidcController.state.value)
    }

    @Test
    fun sessionScopedDataIsDroppedWhenTheSessionChangesButNotOnRestore() = runTest {
        val storage = InMemorySecureStorage()
        var changes = 0
        val gateway = LoginGateway(IssuedToken("issued-token", now + 1_000_000))
        val controller = SessionController(storage, gateway, clock, backgroundScope, onSessionChanged = { changes++ })
        controller.restore()
        assertEquals(0, changes)

        controller.signIn("https://halo.local", "testuser", "hunter22")
        assertEquals(1, changes)

        // The next launch restores the same session and keeps what it left.
        val relaunched = SessionController(storage, NoNetworkGateway(), clock, backgroundScope, onSessionChanged = { changes++ })
        relaunched.restore()
        assertEquals(1, changes)

        relaunched.signOut()
        assertEquals(2, changes)
    }

    @Test
    fun failedSignInLeavesNoSessionBehind() = runTest {
        val storage = InMemorySecureStorage()
        val gateway = LoginGateway(failure = LocalAuthException(401, "invalid credentials"))
        val controller = SessionController(storage, gateway, clock, backgroundScope)
        controller.restore()

        assertFailsWith<LocalAuthException> {
            controller.signIn("https://halo.local", "testuser", "wrong")
        }

        assertEquals(SessionState.SignedOut, controller.state.value)
        assertNull(storage.read(AuthStorageKeys.LocalSession))
    }

    @Test
    fun continuingWithoutAnAccountIsRememberedUntilASessionReplacesIt() = runTest {
        val storage = InMemorySecureStorage()
        val profile = PlatformDeviceStore(storage, FakeStore())
        val controller = SessionController(storage, LoginGateway(IssuedToken("t", now + 1_000_000)), clock, backgroundScope, deviceProfile = profile)
        controller.restore()
        assertEquals(SessionState.SignedOut, controller.state.value)

        controller.continueWithoutAccount()
        assertEquals(SessionState.Device, controller.state.value)
        assertTrue(profile.hasProfile())

        // A later launch goes straight back to it.
        val relaunched = SessionController(storage, NoNetworkGateway(), clock, backgroundScope, deviceProfile = profile)
        relaunched.restore()
        assertEquals(SessionState.Device, relaunched.state.value)

        // Opening sign-in leaves the phone's data alone, and signing in wins over it.
        val generation = controller.sessionGeneration.value
        controller.startSignIn()
        assertEquals(SessionState.SignedOut, controller.state.value)
        assertEquals(generation + 1, controller.sessionGeneration.value)
        assertTrue(profile.hasProfile())
        controller.signIn("https://halo.local", "testuser", "hunter22")
        controller.continueWithoutAccount()
        assertEquals(SessionState.SignedIn(SessionKind.Local, "https://halo.local"), controller.state.value)

        val signedInLaunch = SessionController(storage, NoNetworkGateway(), clock, backgroundScope, deviceProfile = profile)
        signedInLaunch.restore()
        assertEquals(SessionState.SignedIn(SessionKind.Local, "https://halo.local"), signedInLaunch.state.value)
    }

    @Test
    fun definitiveRefreshRejectionIsPublishedThroughTheGenerationBoundPath() = runTest {
        val storage = InMemorySecureStorage()
        storage.write(
            AuthStorageKeys.LocalSession,
            """{"serverUrl":"https://halo.local","token":"t1","expiresAt":${now + 1_000_000}}""",
        )
        val gateway = LoginGateway(refreshFailure = LocalAuthException(401, "session expired"))
        val controller = SessionController(storage, gateway, clock, backgroundScope)
        controller.restore()
        val rejectedGeneration = controller.sessionGeneration.value

        assertNull(controller.tokenProvider.refreshAccessToken())
        // The token owner clears rejected local credentials immediately, but
        // only the API client's generation-bound callback may publish logout.
        assertEquals(SessionState.SignedIn(SessionKind.Local, "https://halo.local"), controller.state.value)
        controller.rejectSession(rejectedGeneration)

        assertEquals(SessionState.SignedOut, controller.state.value)
        assertNull(storage.read(AuthStorageKeys.LocalSession))
        assertEquals(SessionController.RejectionNotice, controller.loginNotice.value)
    }

    @Test
    fun concurrentRejectionsClearAndPublishExactlyOnce() = runTest {
        val port = FakeOidcPort(persistedServerUrl = "https://halo.example.com")
        val controller = SessionController(InMemorySecureStorage(), NoNetworkGateway(), clock, backgroundScope, port)
        controller.restore()
        val rejectedGeneration = controller.sessionGeneration.value

        List(5) { async { controller.rejectSession(rejectedGeneration) } }.awaitAll()

        assertEquals(1, port.signOutCount)
        assertEquals(rejectedGeneration + 1, controller.sessionGeneration.value)
        assertEquals(SessionState.SignedOut, controller.state.value)
        assertEquals(SessionController.RejectionNotice, controller.loginNotice.value)
    }

    @Test
    fun staleGenerationCannotClearANewerSession() = runTest {
        val storage = InMemorySecureStorage()
        storage.write(
            AuthStorageKeys.LocalSession,
            """{"serverUrl":"https://old.local","token":"old","expiresAt":${now + 1_000_000}}""",
        )
        val gateway = LoginGateway(IssuedToken("new-token", now + 2_000_000))
        val controller = SessionController(storage, gateway, clock, backgroundScope)
        controller.restore()
        val staleGeneration = controller.sessionGeneration.value
        controller.signOut()
        controller.signIn("https://new.local", "new-user", "hunter22")

        controller.rejectSession(staleGeneration)

        assertEquals(SessionState.SignedIn(SessionKind.Local, "https://new.local"), controller.state.value)
        assertEquals("new-token", controller.tokenProvider.accessToken())
        assertNotNull(storage.read(AuthStorageKeys.LocalSession))
        assertNull(controller.loginNotice.value)
    }

    @Test
    fun signOutClearsTheSessionButKeepsTheServerUrlPrefill() = runTest {
        val storage = InMemorySecureStorage()
        val gateway = LoginGateway(IssuedToken("issued-token", now + 1_000_000))
        val controller = SessionController(storage, gateway, clock, backgroundScope)
        controller.restore()
        controller.signIn("https://halo.local", "testuser", "hunter22")

        controller.signOut()

        assertEquals(SessionState.SignedOut, controller.state.value)
        assertNull(storage.read(AuthStorageKeys.LocalSession))
        assertEquals("https://halo.local", controller.storedServerUrl())
    }

    @Test
    fun reSigningInMovesTheGenerationEvenWhenTheStateCannotChange() = runTest {
        val storage = InMemorySecureStorage()
        val gateway = LoginGateway(IssuedToken("issued-token", now + 1_000_000))
        val controller = SessionController(storage, gateway, clock, backgroundScope)
        controller.restore()
        controller.signIn("https://halo.local", "first-user", "hunter22")
        val firstState = controller.state.value
        val firstGeneration = controller.sessionGeneration.value

        controller.signOut()
        controller.signIn("https://halo.local", "second-user", "hunter22")

        // The whole point: two different users on one server produce an
        // equal SessionState, so a StateFlow collector sees no emission. Only
        // the generation distinguishes them, and per-session resources (caches
        // keyed by user) must be rebuilt on it or they leak across accounts.
        assertEquals(firstState, controller.state.value)
        assertTrue(
            controller.sessionGeneration.value > firstGeneration,
            "generation must advance across a re-sign-in",
        )
    }

    // ------------------------------------------------------------------
    // OIDC arm (fake port; the wire lives with the native host)
    // ------------------------------------------------------------------

    @Test
    fun restorePrefersLocalThenFallsBackToTheOidcPort() = runTest {
        val port = FakeOidcPort(persistedServerUrl = "https://halo.example.com")
        val controller = SessionController(InMemorySecureStorage(), NoNetworkGateway(), clock, backgroundScope, port)

        controller.restore()

        assertEquals(SessionState.SignedIn(SessionKind.Oidc, "https://halo.example.com"), controller.state.value)
    }

    @Test
    fun oidcSuccessEventEstablishesTheSessionAndTheServerPrefill() = runTest {
        val storage = InMemorySecureStorage()
        val controller = SessionController(storage, NoNetworkGateway(), clock, backgroundScope, FakeOidcPort())
        controller.restore()

        controller.onAuthEvent(AuthEvent.OidcSucceeded("https://halo.example.com", "proof"))

        assertEquals(SessionState.SignedIn(SessionKind.Oidc, "https://halo.example.com"), controller.state.value)
        assertEquals("https://halo.example.com", controller.storedServerUrl())
    }

    @Test
    fun tokenProviderDispatchesToTheOidcPortWhileOidcIsSignedIn() = runTest {
        val port = FakeOidcPort(persistedServerUrl = "https://halo.example.com", token = "oidc-token")
        val controller = SessionController(InMemorySecureStorage(), NoNetworkGateway(), clock, backgroundScope, port)
        controller.restore()

        assertEquals("oidc-token", controller.tokenProvider.accessToken())
        assertEquals(false, port.lastForceRefresh)
        assertEquals("oidc-token", controller.tokenProvider.refreshAccessToken())
        assertEquals(true, port.lastForceRefresh)
    }

    @Test
    fun oidcTransportFailureThrowsAndNeverSignsOut() = runTest {
        val port = FakeOidcPort(
            persistedServerUrl = "https://halo.example.com",
            tokenFailure = IllegalStateException("refresh request failed"),
        )
        val controller = SessionController(InMemorySecureStorage(), NoNetworkGateway(), clock, backgroundScope, port)
        controller.restore()

        assertFailsWith<IllegalStateException> { controller.tokenProvider.accessToken() }

        // The invariant both arms share: only a definitive rejection may end a
        // session, and a transport failure is not one.
        assertEquals(SessionState.SignedIn(SessionKind.Oidc, "https://halo.example.com"), controller.state.value)
    }

    @Test
    fun invalidationEventSignsOutOnlyTheOidcSessionItBelongsTo() = runTest {
        val port = FakeOidcPort(persistedServerUrl = "https://halo.example.com")
        val controller = SessionController(InMemorySecureStorage(), NoNetworkGateway(), clock, backgroundScope, port)
        controller.restore()

        controller.onAuthEvent(AuthEvent.OidcSessionInvalidated)
        assertEquals(SessionState.SignedOut, controller.state.value)
        assertEquals(SessionController.RejectionNotice, controller.loginNotice.value)
    }

    @Test
    fun staleInvalidationCannotClobberALocalSession() = runTest {
        val storage = InMemorySecureStorage()
        val gateway = LoginGateway(IssuedToken("issued-token", now + 1_000_000))
        val controller = SessionController(storage, gateway, clock, backgroundScope, FakeOidcPort())
        controller.restore()
        controller.signIn("https://halo.local", "testuser", "hunter22")

        // A late OIDC invalidation (e.g. from a superseded session's in-flight
        // refresh) must not sign out the local session that replaced it.
        controller.onAuthEvent(AuthEvent.OidcSessionInvalidated)

        assertEquals(SessionState.SignedIn(SessionKind.Local, "https://halo.local"), controller.state.value)
    }

    @Test
    fun resetHatchClearsBothArmsBeforeRestoreCanRun() = runTest {
        val storage = InMemorySecureStorage()
        storage.write(
            AuthStorageKeys.LocalSession,
            """{"serverUrl":"https://halo.local","token":"t1","expiresAt":${now + 1_000_000}}""",
        )
        val port = FakeOidcPort(persistedServerUrl = "https://halo.example.com")
        val controller = SessionController(storage, NoNetworkGateway(), clock, backgroundScope, port)

        controller.resetPersistedSessions()
        controller.restore()

        assertEquals(SessionState.SignedOut, controller.state.value)
        assertNull(storage.read(AuthStorageKeys.LocalSession))
        assertEquals(1, port.signOutCount)
        // The hatch is automation plumbing: it must never pop the IdP's
        // browser logout, which only the user-facing sign-out runs.
        assertEquals(false, port.lastEndIdpSession)
    }

    @Test
    fun userSignOutEndsTheIdpBrowserSession() = runTest {
        val port = FakeOidcPort(persistedServerUrl = "https://halo.example.com")
        val controller = SessionController(InMemorySecureStorage(), NoNetworkGateway(), clock, backgroundScope, port)
        controller.restore()

        controller.signOut()
        while (port.signOutCount == 0) kotlinx.coroutines.yield()

        assertEquals(SessionState.SignedOut, controller.state.value)
        assertEquals(true, port.lastEndIdpSession)
    }

    private class FakeOidcPort(
        var persistedServerUrl: String? = null,
        var token: String? = null,
        var tokenFailure: Throwable? = null,
    ) : OidcSessionPort {
        var lastForceRefresh: Boolean? = null
            private set
        var signOutCount = 0
            private set
        var lastEndIdpSession: Boolean? = null
            private set

        override fun restoreSession(): String? = persistedServerUrl

        override suspend fun accessToken(forceRefresh: Boolean): String? {
            lastForceRefresh = forceRefresh
            tokenFailure?.let { throw it }
            return if (persistedServerUrl != null) token else null
        }

        override suspend fun signOut(endIdpSession: Boolean) {
            signOutCount += 1
            lastEndIdpSession = endIdpSession
            persistedServerUrl = null
        }
    }

    private class NoNetworkGateway : LocalAuthGateway {
        override suspend fun login(serverUrl: String, username: String, password: String): IssuedToken =
            error("network use is a test failure here")

        override suspend fun refresh(serverUrl: String, token: String): IssuedToken =
            error("network use is a test failure here")
    }

    private class LoginGateway(
        private val issued: IssuedToken? = null,
        private val failure: Throwable? = null,
        private val refreshFailure: Throwable? = null,
    ) : LocalAuthGateway {
        override suspend fun login(serverUrl: String, username: String, password: String): IssuedToken {
            failure?.let { throw it }
            return issued ?: error("no login result configured")
        }

        override suspend fun refresh(serverUrl: String, token: String): IssuedToken {
            refreshFailure?.let { throw it }
            return issued ?: error("no refresh result configured")
        }
    }
}
