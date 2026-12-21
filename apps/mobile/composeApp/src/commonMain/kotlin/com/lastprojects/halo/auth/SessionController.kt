package com.lastprojects.halo.auth

import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import com.lastprojects.halo.device.DeviceProfileStore
import com.lastprojects.halo.device.NoDeviceProfile

enum class SessionKind { Local, Oidc, Addon }

sealed interface SessionState {
    /** Persisted-session lookup has not completed; render nothing auth-dependent yet. */
    data object Restoring : SessionState
    data object SignedOut : SessionState
    data class SignedIn(val kind: SessionKind, val serverUrl: String) : SessionState

    /** Halo without an account: everything is answered and kept on this phone. */
    data object Device : SessionState
}

/** The login form's local-mode submit target; throws on failure, [LocalAuthException] for server rejections. */
fun interface LocalAuthenticator {
    suspend fun signIn(serverUrl: String, username: String, password: String)
}

/**
 * App-level session authority: restore on launch, sign-in, sign-out, and the
 * [TokenProvider] the API client draws bearer tokens from.
 *
 * Three arms: the server's two built-in auth modes, plus a sign-in add-on's
 * ([SignInAddon]) for any other mode this build carries. The local and add-on
 * arms live entirely here ([LocalSessionManager], [AddonSessionManager]; an
 * add-on borrows only the platform's browser); the OIDC arm's wire and
 * persistence live with the native host behind [OidcSessionPort], and this
 * controller only folds its outcomes into state. All arms share the
 * invariant: a session ends ONLY on the server's definitive rejection (local
 * refresh 401 / OIDC `invalid_grant` / the server refusing an add-on session
 * on recheck), never on a transport failure.
 *
 * Without an account the state is [SessionState.Device], which no server can
 * end. [deviceProfile] marks that mode as in use, so a launch with no session
 * returns to it; the profile outlives a sign-in until the phone's data has
 * moved into the account.
 */
class SessionController(
    private val storage: SecureStorage,
    private val gateway: LocalAuthGateway,
    clock: EpochClock,
    private val scope: CoroutineScope,
    private val oidcPort: OidcSessionPort = NoOidcSessionPort,
    private val addons: List<SignInAddon> = emptyList(),
    private val browserSignIn: BrowserSignInPort = NoBrowserSignIn,
    sessionRecheck: HaloSessionRecheck = NoHaloSessionRecheck,
    private val deviceProfile: DeviceProfileStore = NoDeviceProfile,
    /**
     * Runs when one session gives way to another (a sign-in, a sign-out, a
     * switch to or from Halo without an account), never on launch's restore.
     * What the phone keeps for the session in force, such as its settings
     * mirror, belongs to that session alone.
     */
    private val onSessionChanged: () -> Unit = {},
) : LocalAuthenticator, AddonAuthenticator {

    val localSessions = LocalSessionManager(
        storage = storage,
        gateway = gateway,
        clock = clock,
        scope = scope,
    )

    val addonSessions = AddonSessionManager(
        storage = storage,
        recheck = sessionRecheck,
        scope = scope,
    )

    private val _state = MutableStateFlow<SessionState>(SessionState.Restoring)
    val state: StateFlow<SessionState> = _state

    private val _sessionGeneration = MutableStateFlow(0)

    /**
     * Counts session writes, so "a different session is current" is observable
     * even when [state] cannot express it.
     *
     * [SessionState.SignedIn] is a data class in a [StateFlow], which conflates
     * equal values: signing in as a *different user on the same server* emits
     * nothing at all. Anything keyed on [state] alone would keep serving the
     * previous user's cached library to the new one. Consumers that own
     * per-session resources must key on this as well.
     */
    val sessionGeneration: StateFlow<Int> = _sessionGeneration

    private val _loginNotice = MutableStateFlow<String?>(null)
    val loginNotice: StateFlow<String?> = _loginNotice

    /** Concurrent 401s may all arrive together, but only one may end a session. */
    private val rejectionGuard = Mutex()

    /**
     * The one place session state is written. The counter moves first, so a
     * consumer reacting to [state] never observes a new session under the old
     * generation.
     */
    private fun publish(next: SessionState, restored: Boolean = false) {
        if (!restored) onSessionChanged()
        _sessionGeneration.value += 1
        _state.value = next
    }

    /**
     * Serves whichever arm is signed in. The dispatch happens per call, not at
     * construction, so a sign-out or mode switch mid-session can never leave a
     * caller holding the wrong arm's provider.
     */
    val tokenProvider: TokenProvider = object : TokenProvider {
        override suspend fun accessToken(): String? = when (currentKind()) {
            SessionKind.Local -> localSessions.accessToken()
            SessionKind.Oidc -> oidcPort.accessToken(forceRefresh = false)
            SessionKind.Addon -> addonSessions.accessToken()
            null -> null
        }

        override suspend fun refreshAccessToken(): String? = when (currentKind()) {
            SessionKind.Local -> localSessions.refreshAccessToken()
            SessionKind.Oidc -> oidcPort.accessToken(forceRefresh = true)
            SessionKind.Addon -> addonSessions.refreshAccessToken()
            null -> null
        }
    }

    /**
     * Restore reads only device storage — a persisted session boots straight
     * to signed-in with no network, so an offline launch still reaches the
     * app. Token validity is tested lazily by the first API call. The arms
     * are deployment-exclusive server-side, so at most one can hold a
     * persisted session; local is checked first only for determinism. With
     * none, a phone used without an account goes back to that.
     */
    fun restore() {
        _loginNotice.value = null
        val local = localSessions.restore()
        if (local != null) {
            publish(SessionState.SignedIn(SessionKind.Local, local.serverUrl), restored = true)
            return
        }
        val addon = addonSessions.restore()
        if (addon != null) {
            publish(SessionState.SignedIn(SessionKind.Addon, addon.serverUrl), restored = true)
            return
        }
        val oidcServerUrl = oidcPort.restoreSession()
        publish(
            when {
                oidcServerUrl != null -> SessionState.SignedIn(SessionKind.Oidc, oidcServerUrl)
                deviceProfile.hasProfile() -> SessionState.Device
                else -> SessionState.SignedOut
            },
            restored = true,
        )
    }

    /**
     * Starts Halo without an account, or resumes it: an earlier profile's data
     * may still be waiting to move into an account. Ignored while signed in.
     */
    fun continueWithoutAccount() {
        if (_state.value is SessionState.SignedIn) return
        deviceProfile.createProfile()
        _loginNotice.value = null
        publish(SessionState.Device)
    }

    /**
     * Leaves Halo without an account for the sign-in screen. The phone's data
     * stays where it is: signing in moves it into the account, and continuing
     * without one again picks it back up.
     */
    fun startSignIn() {
        if (_state.value != SessionState.Device) return
        _loginNotice.value = null
        publish(SessionState.SignedOut)
    }

    override suspend fun signIn(serverUrl: String, username: String, password: String) {
        val issued = gateway.login(serverUrl, username, password)
        localSessions.establish(LocalSessionData(serverUrl = serverUrl, token = issued.token, expiresAt = issued.expiresAt))
        // Survives sign-out on purpose: the login form prefills the last server.
        storage.write(AuthStorageKeys.ServerUrl, serverUrl)
        _loginNotice.value = null
        publish(SessionState.SignedIn(SessionKind.Local, serverUrl))
    }

    /**
     * The whole add-on sign-in: the add-on's own flow (the platform's browser
     * step included), then persistence. Throws on failure and leaves no
     * session behind; [SignInAddonException] carries a message meant for the user.
     */
    override suspend fun signInWithAddon(serverUrl: String, config: AuthConfig.Addon) {
        val signedIn = config.addon.signIn(serverUrl, config.fields, browserSignIn)
        addonSessions.establish(
            AddonSession(mode = config.addon.mode, serverUrl = serverUrl, token = signedIn.token, extras = signedIn.extras),
        )
        // Survives sign-out on purpose: the login form prefills the last server.
        storage.write(AuthStorageKeys.ServerUrl, serverUrl)
        _loginNotice.value = null
        publish(SessionState.SignedIn(SessionKind.Addon, serverUrl))
    }

    /**
     * Keeps the session a device sign-in (a code approved on a phone)
     * produced, exactly as the password or add-on sign-in it stands in for
     * keeps its own: same persistence, same post-401 rule.
     */
    fun establishDeviceSession(serverUrl: String, session: DeviceSession) {
        val kind = when (session) {
            is DeviceSession.Local -> {
                localSessions.establish(LocalSessionData(serverUrl = serverUrl, token = session.token, expiresAt = session.expiresAt))
                SessionKind.Local
            }
            is DeviceSession.Addon -> {
                addonSessions.establish(
                    AddonSession(
                        mode = session.mode,
                        serverUrl = serverUrl,
                        token = session.signedIn.token,
                        extras = session.signedIn.extras,
                    ),
                )
                SessionKind.Addon
            }
            // The platform's OIDC owner keeps it, as after a browser sign-in.
            is DeviceSession.Oidc -> {
                session.keep()
                SessionKind.Oidc
            }
        }
        // Survives sign-out on purpose: the login form prefills the last server.
        storage.write(AuthStorageKeys.ServerUrl, serverUrl)
        _loginNotice.value = null
        publish(SessionState.SignedIn(kind, serverUrl))
    }

    /**
     * Folds native-host auth outcomes into session state. Success means the
     * host already persisted the session — this only mirrors it into state
     * (and the server prefill). Invalidation is honoured only while an OIDC
     * session is current: a stale event from a superseded session must not
     * sign out whatever replaced it.
     */
    fun onAuthEvent(event: AuthEvent) {
        when (event) {
            is AuthEvent.OidcSucceeded -> {
                storage.write(AuthStorageKeys.ServerUrl, event.serverUrl)
                _loginNotice.value = null
                publish(SessionState.SignedIn(SessionKind.Oidc, event.serverUrl))
            }
            AuthEvent.OidcSessionInvalidated -> {
                if (currentKind() == SessionKind.Oidc) {
                    // The native port emits this only after it has cleared its
                    // persisted session. Publishing synchronously preserves
                    // event ordering with a later OIDC success on the same
                    // channel; a concurrent client callback then sees the
                    // advanced generation and becomes a no-op.
                    _loginNotice.value = RejectionNotice
                    publish(SessionState.SignedOut)
                }
            }
            is AuthEvent.OidcFailed -> Unit
        }
    }

    /**
     * Clears every arm unconditionally. This backs the explicit sign-out
     * button and the automation reset hatch, and neither may leave another
     * arm restorable. The OIDC side goes through its port off-path, and an
     * add-on session is ended with its add-on off-path too: both are network
     * best-effort and must not block the state flip.
     */
    fun signOut() {
        localSessions.clear()
        scope.launch { runCatching { oidcPort.signOut(endIdpSession = true) } }
        addonSessions.clearAndTake()?.let { ended ->
            val addon = addons.firstOrNull { it.mode == ended.mode }
            if (addon != null) scope.launch { runCatching { addon.signOut(ended) } }
        }
        _loginNotice.value = null
        publish(SessionState.SignedOut)
    }

    /**
     * Ends only the session that issued a definitively rejected request.
     *
     * The graph captures [expectedGeneration] when it is created. A callback
     * from that graph is stale as soon as sign-out or another sign-in advances
     * the generation, so it cannot clear the replacement session. The mutex
     * also folds a burst of concurrent 401s into one persisted clear and one
     * state transition. Persistence is cleared before SignedOut is published.
     */
    suspend fun rejectSession(expectedGeneration: Int) {
        rejectionGuard.withLock {
            if (expectedGeneration != _sessionGeneration.value) return
            val signedIn = _state.value as? SessionState.SignedIn ?: return
            when (signedIn.kind) {
                SessionKind.Local -> localSessions.clear()
                SessionKind.Oidc -> oidcPort.signOut(endIdpSession = false)
                SessionKind.Addon -> addonSessions.clear()
            }
            // OIDC clearing is suspendable. A newer session may have landed
            // while it completed, and its state must win.
            if (expectedGeneration != _sessionGeneration.value) return
            _loginNotice.value = RejectionNotice
            publish(SessionState.SignedOut)
        }
    }

    /**
     * The automation reset hatch's variant of [signOut]: awaits the OIDC
     * clear, because the hatch is immediately followed by [restore] and a
     * fire-and-forget clear could lose that race and resurrect the session
     * it was meant to wipe. (The native side keeps this fast: its storage
     * clear is synchronous and only the revoke request is fire-and-forget.)
     * Halo without an account is wiped too, or [restore] would land in it
     * instead of on the sign-in screen the suites expect.
     */
    suspend fun resetPersistedSessions() {
        localSessions.clear()
        addonSessions.clear()
        deviceProfile.clear()
        runCatching { oidcPort.signOut(endIdpSession = false) }
        _loginNotice.value = null
        publish(SessionState.SignedOut)
    }

    /** Last server a sign-in succeeded against; prefill only, never trusted as a session. */
    fun storedServerUrl(): String? = storage.read(AuthStorageKeys.ServerUrl)

    private fun currentKind(): SessionKind? = (_state.value as? SessionState.SignedIn)?.kind

    companion object {
        const val RejectionNotice = "Your session is no longer valid. Sign in again."
    }
}
