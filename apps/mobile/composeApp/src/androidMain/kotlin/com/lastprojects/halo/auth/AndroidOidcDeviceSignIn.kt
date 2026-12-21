package com.lastprojects.halo.auth

import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.contentOrNull
import kotlinx.serialization.json.jsonPrimitive

/**
 * A TV's sign-in to an OIDC server with a code approved on a phone: the
 * provider's device authorization grant (RFC 8628). The TV asks the provider
 * for a code, shows it, and asks the token endpoint until the viewer has
 * approved it in the provider's own pages on the phone.
 *
 * The approved session is handed to [keep], the owner of browser sign-ins'
 * sessions, so it refreshes, rotates and signs out exactly as one of those
 * does. It is built when the approval arrives and kept only when the sign-in
 * screen accepts it ([DeviceSession.Oidc.keep]).
 *
 * The provider's addresses are held to the same rule as a browser sign-in's:
 * HTTPS, or plain HTTP on this device only.
 */
internal class AndroidOidcDeviceSignIn(
    private val wire: AndroidOidcWire,
    private val keep: (AndroidOidcSession) -> Unit,
    private val nowMs: () -> Long = System::currentTimeMillis,
) : DeviceSignIn {
    override suspend fun start(serverUrl: String, config: JsonObject): DeviceChallenge {
        val issuer = config.text("issuer") ?: throw DeviceSignInException(NotOffered)
        val clientId = config.text("clientId") ?: throw DeviceSignInException(NotOffered)
        val scopes = (config["scopes"] as? JsonArray)?.mapNotNull { runCatching { it.jsonPrimitive.contentOrNull }.getOrNull() }
            ?: throw DeviceSignInException(NotOffered)
        if (!AndroidOidcProtocol.allowsEndpoint(issuer)) throw DeviceSignInException(NeedsHttps)

        val endpoints = try {
            wire.discover(issuer)
        } catch (refused: IllegalArgumentException) {
            // The discovery document named an address this app won't use, or did not match.
            throw DeviceSignInException(refused.message?.let { "This server's sign-in can't be used: $it." } ?: NotOffered)
        }
        val deviceEndpoint = endpoints.deviceAuthorizationEndpoint ?: throw DeviceSignInException(NotOffered)
        val reply = wire.postForm(deviceEndpoint, AndroidOidcProtocol.deviceAuthorizationForm(clientId, scopes))
        return when (val answer = AndroidOidcProtocol.parseDeviceAuthorization(reply)) {
            is AndroidDeviceAuthorization.Issued -> DeviceChallenge(
                deviceCode = answer.deviceCode,
                userCode = answer.userCode,
                verificationUrl = answer.verificationUri,
                verificationUrlComplete = answer.verificationUriComplete,
                expiresInSeconds = answer.expiresInSeconds,
                intervalSeconds = answer.intervalSeconds,
                extras = buildMap {
                    put(IssuerKey, issuer)
                    put(ClientIdKey, clientId)
                    put(TokenEndpointKey, endpoints.tokenEndpoint)
                    endpoints.revocationEndpoint?.let { put(RevocationEndpointKey, it) }
                    endpoints.endSessionEndpoint?.let { put(EndSessionEndpointKey, it) }
                },
            )
            is AndroidDeviceAuthorization.Refused -> when {
                answer.status == 429 -> throw DeviceSignInException(TooMany)
                // A server error is worth trying again; the screen says it couldn't reach the server.
                answer.status >= 500 -> throw IllegalStateException("HTTP ${answer.status}")
                else -> throw DeviceSignInException(answer.description ?: NotOffered)
            }
        }
    }

    override suspend fun poll(serverUrl: String, challenge: DeviceChallenge): DevicePollResult {
        val issuer = challenge.extras[IssuerKey]
        val clientId = challenge.extras[ClientIdKey]
        val tokenEndpoint = challenge.extras[TokenEndpointKey]
        if (issuer == null || clientId == null || tokenEndpoint == null) throw DeviceSignInException(GetNewCode)

        val reply = wire.postForm(
            tokenEndpoint,
            AndroidOidcProtocol.tokenForm(
                grantType = AndroidOidcProtocol.DeviceCodeGrantType,
                clientId = clientId,
                values = listOf("device_code" to challenge.deviceCode),
            ),
        )
        return when (val answer = AndroidOidcProtocol.parseDeviceTokenReply(reply)) {
            is AndroidDeviceTokenReply.Issued -> {
                val refreshToken = answer.tokens.refreshToken
                    ?: throw DeviceSignInException("The server didn't let this TV stay signed in. Get a new code.")
                val session = AndroidOidcSession(
                    serverUrl = serverUrl,
                    issuer = issuer,
                    clientId = clientId,
                    tokenEndpoint = tokenEndpoint,
                    revocationEndpoint = challenge.extras[RevocationEndpointKey],
                    endSessionEndpoint = challenge.extras[EndSessionEndpointKey],
                    accessToken = answer.tokens.accessToken,
                    accessTokenExpiresAtMs = AndroidOidcProtocol.expiresAtMs(nowMs(), answer.tokens.expiresInSeconds),
                    refreshToken = refreshToken,
                    idToken = answer.tokens.idToken,
                )
                DevicePollResult.Approved(DeviceSession.Oidc { keep(session) })
            }
            is AndroidDeviceTokenReply.Refused -> when (answer.error) {
                "authorization_pending" -> DevicePollResult.Pending
                "slow_down" -> DevicePollResult.SlowDown
                "access_denied" -> DevicePollResult.Denied
                // Ran out, already used, or no longer known to the server.
                "expired_token", "invalid_grant" -> DevicePollResult.Expired
                else -> when {
                    // A busy or failing server: ask again at the next turn.
                    answer.status >= 500 || answer.status == 429 -> throw IllegalStateException("HTTP ${answer.status}")
                    else -> throw DeviceSignInException(answer.description ?: "The server refused the sign-in. Get a new code.")
                }
            }
        }
    }

    private fun JsonObject.text(key: String): String? =
        runCatching { this[key]?.jsonPrimitive?.contentOrNull }.getOrNull()?.takeIf(String::isNotBlank)

    private companion object {
        const val IssuerKey = "issuer"
        const val ClientIdKey = "clientId"
        const val TokenEndpointKey = "tokenEndpoint"
        const val RevocationEndpointKey = "revocationEndpoint"
        const val EndSessionEndpointKey = "endSessionEndpoint"

        const val NotOffered = "This server cannot sign in a TV with a phone."
        const val NeedsHttps = "Use the server's https:// address to sign in a TV."
        const val TooMany = "Too many sign-ins from this network. Try again in a few minutes."
        const val GetNewCode = "Signing in didn't work. Get a new code and try again."
    }
}
