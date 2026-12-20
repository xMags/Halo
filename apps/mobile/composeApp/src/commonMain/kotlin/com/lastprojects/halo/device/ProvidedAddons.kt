package com.lastprojects.halo.device

import com.lastprojects.halo.api.Manifest
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import okio.ByteString.Companion.encodeUtf8

/*
 * Add-ons another installed add-on already answers for, for Halo without an
 * account. A port of `packages/core/src/addon/provided.ts` (the desktop app's
 * is `core/addons/ProvidedAddons`), all held to
 * `packages/core/test/vectors/provided-addons.json`.
 *
 * An add-on may list in its manifest the add-ons it asks on the viewer's
 * behalf: `providedAddons: [{id, transportUrlSha256}]`, the lowercase hex
 * SHA-256 of each one's manifest address (the address can carry the owner's
 * keys, so only its digest is published). The viewer's own copy of such an
 * add-on is then treated as a personal copy of an add-on for everyone
 * (`providedGlobally`): left out of resolution, catalogs and Home, still
 * installed, and back in use once nothing in use provides it.
 *
 * - An add-on the viewer turned off provides nothing.
 * - Only object entries whose `transportUrlSha256` is 64 hex characters
 *   count, compared case-insensitively; only the first [MaxProvidedEntries]
 *   are read.
 * - An add-on that itself lists provided add-ons is never left out.
 * - Addresses are matched exactly as stored.
 * - Each left-out add-on names the first provider in installed order.
 */

internal const val MaxProvidedEntries = 100

private val Digest = Regex("^[0-9a-f]{64}$")

internal data class ProvidingCandidate(
    val id: String,
    val transportUrl: String,
    val manifest: Manifest,
    val turnedOff: Boolean = false,
)

/** The lowercased digests [manifest] says it provides, well-formed entries only. */
internal fun providedDigests(manifest: Manifest): Set<String> {
    val list = manifest.providedAddons as? JsonArray ?: return emptySet()
    return list.take(MaxProvidedEntries).mapNotNull { item ->
        val digest = (item as? JsonObject)?.get("transportUrlSha256") as? JsonPrimitive
        if (digest == null || !digest.isString) return@mapNotNull null
        digest.content.lowercase().takeIf { Digest.matches(it) }
    }.toSet()
}

/** Lowercase hex SHA-256 of the address's UTF-8 bytes. */
internal fun transportUrlDigest(transportUrl: String): String = transportUrl.encodeUtf8().sha256().hex()

/** Each provided add-on's id, mapped to the id of the add-on that provides it. */
internal fun providedAddons(addons: List<ProvidingCandidate>): Map<String, String> {
    val providers = addons
        .filterNot { it.turnedOff }
        .map { it.id to providedDigests(it.manifest) }
        .filter { (_, digests) -> digests.isNotEmpty() }
    if (providers.isEmpty()) return emptyMap()
    val provided = LinkedHashMap<String, String>()
    for (addon in addons) {
        if (providedDigests(addon.manifest).isNotEmpty()) continue
        val digest = transportUrlDigest(addon.transportUrl)
        val by = providers.firstOrNull { (id, digests) -> id != addon.id && digest in digests } ?: continue
        provided[addon.id] = by.first
    }
    return provided
}
