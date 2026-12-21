package com.lastprojects.halo.auth

import kotlinx.coroutines.test.runTest
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertIs
import kotlin.test.assertNull
import kotlin.test.assertTrue

class AndroidOidcDeviceSignInTest {
    private val config = JsonObject(
        mapOf(
            "issuer" to JsonPrimitive("https://media.example/oidc"),
            "clientId" to JsonPrimitive("halo"),
            "scopes" to JsonArray(listOf(JsonPrimitive("openid"), JsonPrimitive("offline_access"))),
        ),
    )

    private val endpoints = AndroidOidcEndpoints(
        authorizationEndpoint = "https://media.example/oidc/auth",
        tokenEndpoint = "https://media.example/oidc/token",
        revocationEndpoint = "https://media.example/oidc/token/revocation",
        endSessionEndpoint = "https://media.example/oidc/session/end",
        deviceAuthorizationEndpoint = "https://media.example/oidc/device/auth",
    )

    /** Answers each form post with the next reply, and remembers what was posted where. */
    private class FakeWire(
        private val endpoints: AndroidOidcEndpoints,
        replies: List<AndroidFormReply>,
    ) : AndroidOidcWire {
        val posts = mutableListOf<Pair<String, String>>()
        private val queue = ArrayDeque(replies)

        override suspend fun discover(issuer: String) = endpoints

        override suspend fun postToken(endpoint: String, formBody: String): AndroidTokenResult = error("unused")

        override suspend fun revoke(endpoint: String, formBody: String) = Unit

        override suspend fun postForm(endpoint: String, formBody: String): AndroidFormReply {
            posts += endpoint to formBody
            return queue.removeFirst()
        }
    }

    private val issued = AndroidFormReply(
        200,
        """{"device_code":"secret","user_code":"BCDF-GHJK","verification_uri":"https://media.example/oidc/device",""" +
            """"verification_uri_complete":"https://media.example/oidc/device?user_code=BCDF-GHJK","expires_in":600,"interval":5}""",
    )

    @Test
    fun asksTheProviderForACodeAndKeepsTheApprovedSession() = runTest {
        val wire = FakeWire(
            endpoints,
            listOf(
                issued,
                AndroidFormReply(400, """{"error":"authorization_pending"}"""),
                AndroidFormReply(400, """{"error":"slow_down"}"""),
                AndroidFormReply(200, """{"access_token":"access","refresh_token":"refresh","id_token":"id","expires_in":3600}"""),
            ),
        )
        val kept = mutableListOf<AndroidOidcSession>()
        val signIn = AndroidOidcDeviceSignIn(wire, keep = { kept += it }, nowMs = { 1_000L })

        val challenge = signIn.start("https://media.example/halo", config)
        assertEquals("BCDF-GHJK", challenge.userCode)
        assertEquals("https://media.example/oidc/device", challenge.verificationUrl)
        assertEquals("https://media.example/oidc/device?user_code=BCDF-GHJK", challenge.verificationUrlComplete)
        assertEquals("https://media.example/oidc/device/auth" to "client_id=halo&scope=openid%20offline_access", wire.posts.single())

        assertEquals(DevicePollResult.Pending, signIn.poll("https://media.example/halo", challenge))
        assertEquals(DevicePollResult.SlowDown, signIn.poll("https://media.example/halo", challenge))
        val approved = assertIs<DevicePollResult.Approved>(signIn.poll("https://media.example/halo", challenge))
        assertEquals(
            "https://media.example/oidc/token" to
                "grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%3Adevice_code&client_id=halo&device_code=secret",
            wire.posts.last(),
        )

        // Nothing is kept until the sign-in screen accepts it.
        assertTrue(kept.isEmpty())
        assertIs<DeviceSession.Oidc>(approved.session).keep()
        val session = kept.single()
        assertEquals("https://media.example/halo", session.serverUrl)
        assertEquals("https://media.example/oidc", session.issuer)
        assertEquals("https://media.example/oidc/token", session.tokenEndpoint)
        assertEquals("https://media.example/oidc/token/revocation", session.revocationEndpoint)
        assertEquals("https://media.example/oidc/session/end", session.endSessionEndpoint)
        assertEquals("refresh", session.refreshToken)
        assertEquals(1_000L + 3_600_000L, session.accessTokenExpiresAtMs)
    }

    @Test
    fun readsTheEndingsThePhoneCanCause() = runTest {
        fun ending(body: String) = FakeWire(endpoints, listOf(issued, AndroidFormReply(400, body)))
        suspend fun pollOnce(wire: FakeWire): DevicePollResult {
            val signIn = AndroidOidcDeviceSignIn(wire, keep = {})
            return signIn.poll("https://media.example/halo", signIn.start("https://media.example/halo", config))
        }
        assertEquals(DevicePollResult.Denied, pollOnce(ending("""{"error":"access_denied"}""")))
        assertEquals(DevicePollResult.Expired, pollOnce(ending("""{"error":"expired_token"}""")))
        assertEquals(DevicePollResult.Expired, pollOnce(ending("""{"error":"invalid_grant"}""")))
        // A busy server is asked again; a refusal it explains ends the sign-in.
        val busy = FakeWire(endpoints, listOf(issued, AndroidFormReply(503, "busy")))
        assertFailsWith<IllegalStateException> { pollOnce(busy) }
        assertFailsWith<DeviceSignInException> { pollOnce(ending("""{"error":"invalid_client","error_description":"No."}""")) }
        // Tokens with no way to stay signed in are refused.
        val noRefresh = FakeWire(endpoints, listOf(issued, AndroidFormReply(200, """{"access_token":"access","expires_in":60}""")))
        assertFailsWith<DeviceSignInException> { pollOnce(noRefresh) }
    }

    @Test
    fun refusesWhatItCannotUse() = runTest {
        // A provider without the device flow.
        val plain = FakeWire(endpoints.copy(deviceAuthorizationEndpoint = null), emptyList())
        assertFailsWith<DeviceSignInException> { AndroidOidcDeviceSignIn(plain, keep = {}).start("https://media.example/halo", config) }

        // A plain-HTTP provider on the home network: the same rule as a browser sign-in.
        val home = JsonObject(config + ("issuer" to JsonPrimitive("http://192.168.1.20:4810/oidc")))
        val wire = FakeWire(endpoints, emptyList())
        assertFailsWith<DeviceSignInException> { AndroidOidcDeviceSignIn(wire, keep = {}).start("http://192.168.1.20:4810/halo", home) }
        assertTrue(wire.posts.isEmpty())

        // Too many codes from this network.
        val limited = FakeWire(endpoints, listOf(AndroidFormReply(429, """{"error":"slow_down"}""")))
        val error = assertFailsWith<DeviceSignInException> { AndroidOidcDeviceSignIn(limited, keep = {}).start("https://media.example/halo", config) }
        assertTrue(error.message!!.startsWith("Too many sign-ins"))

        // A code page on a plain-HTTP address is not shown; one with no code at all is refused.
        val insecure = AndroidOidcProtocol.parseDeviceAuthorization(
            AndroidFormReply(200, issued.body.replace("https://media.example/oidc/device?", "http://elsewhere.example/?")),
        )
        assertNull(assertIs<AndroidDeviceAuthorization.Issued>(insecure).verificationUriComplete)
        assertIs<AndroidDeviceAuthorization.Refused>(AndroidOidcProtocol.parseDeviceAuthorization(AndroidFormReply(200, "{}")))
    }
}
