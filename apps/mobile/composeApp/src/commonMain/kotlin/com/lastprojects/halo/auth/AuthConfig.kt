package com.lastprojects.halo.auth

import kotlinx.serialization.SerializationException
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.booleanOrNull
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonPrimitive

sealed interface AuthConfig {
    /** The server's own accounts; [deviceSignIn] when a TV can sign in with a code approved on a phone. */
    data class Local(val deviceSignIn: Boolean = false) : AuthConfig

    /**
     * Sign-in through an OpenID Connect provider. [deviceSignIn] when a TV can
     * sign in with a code approved on a phone, through the provider's device
     * authorization grant (RFC 8628).
     */
    data class Oidc(
        val issuer: String,
        val clientId: String,
        val scopes: List<String>,
        val deviceSignIn: Boolean = false,
    ) : AuthConfig

    /**
     * A mode only a [SignInAddon] knows. [fields] is the server's whole
     * `/auth/config` object, untrusted until the add-on has read it.
     */
    data class Addon(
        val addon: SignInAddon,
        val fields: JsonObject,
    ) : AuthConfig
}

object AuthConfigParser {
    private val json = Json { ignoreUnknownKeys = true }

    /** [addons] are the modes beyond local and OIDC this build can sign in with. */
    fun parse(payload: String, addons: List<SignInAddon> = installedSignInAddons): AuthConfig {
        val value = json.parseToJsonElement(payload) as? JsonObject
            ?: throw SerializationException("Auth config must be a JSON object")
        return when (val mode = value.requiredString("mode")) {
            "local" -> AuthConfig.Local(deviceSignIn = value["deviceSignIn"]?.jsonPrimitive?.booleanOrNull == true)
            "oidc" -> AuthConfig.Oidc(
                issuer = value.requiredString("issuer"),
                clientId = value.requiredString("clientId"),
                scopes = value["scopes"]?.jsonArray?.map { it.jsonPrimitive.content }
                    ?: throw SerializationException("OIDC auth config is missing scopes"),
                deviceSignIn = value["deviceSignIn"]?.jsonPrimitive?.booleanOrNull == true,
            )
            else -> addons.firstOrNull { it.mode == mode }?.let { AuthConfig.Addon(it, value) }
                ?: throw SerializationException("This server signs in with \"$mode\", which this build does not include")
        }
    }

    private fun JsonObject.requiredString(key: String): String =
        this[key]?.jsonPrimitive?.content?.takeIf(String::isNotBlank)
            ?: throw SerializationException("Auth config is missing $key")
}
