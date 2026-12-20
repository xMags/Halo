package com.lastprojects.halo.api

import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable
import kotlinx.serialization.Transient
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonPrimitive
import kotlin.math.floor

/**
 * Stremio addon protocol types, as they reach this client.
 *
 * Halo never talks to addons directly — the API fetches, validates, and stores
 * every manifest, and its resolution endpoints return these shapes. That
 * validation is what lets `id`, `version`, and `name` stay non-null here:
 * a manifest missing them is rejected before it can be stored, and a client
 * cannot inject one.
 *
 * Fields addons emit inconsistently are nullable; collections default to empty
 * so a null or absent array degrades into "supports nothing" rather than a
 * failed decode.
 */

@Serializable(with = ManifestResourceSerializer::class)
data class ManifestResource(
    val name: String,
    /** Null when the addon used the shorthand string form, which constrains nothing. */
    val types: List<String>? = null,
    val idPrefixes: List<String>? = null,
)

/** Object form of a manifest resource; only ever used through [ManifestResourceSerializer]. */
@Serializable
internal data class DetailedResource(
    val name: String,
    val types: List<String>? = null,
    val idPrefixes: List<String>? = null,
)

@Serializable
data class CatalogExtra(
    val name: String,
    val isRequired: Boolean = false,
    val options: List<String> = emptyList(),
    val optionsLimit: Int? = null,
)

@Serializable
data class ManifestCatalog(
    val type: String,
    val id: String,
    val name: String? = null,
    val extra: List<CatalogExtra> = emptyList(),
    /** Legacy alternatives to [extra], still emitted alongside it by Cinemeta. */
    val extraSupported: List<String> = emptyList(),
    val extraRequired: List<String> = emptyList(),
) {
    /**
     * Whether this catalog can answer a search query. Both spellings must be
     * checked: addons that predate the `extra` array advertise search only
     * through `extraSupported`, and search rows come from nothing else.
     */
    val supportsSearch: Boolean
        get() = extra.any { it.name == SearchExtra } || extraSupported.contains(SearchExtra)

    /**
     * Whether the search query alone is enough to ask it: a catalog that also
     * insists on another extra (a genre) cannot answer a plain search.
     */
    val needsOnlySearch: Boolean
        get() = extra.none { it.isRequired && it.name != SearchExtra } && extraRequired.all { it == SearchExtra }

    companion object {
        const val SearchExtra = "search"
    }
}

@Serializable
data class ManifestBehaviorHints(
    val adult: Boolean = false,
    val p2p: Boolean = false,
    val configurable: Boolean = false,
    val configurationRequired: Boolean = false,
)

@Serializable
data class Manifest(
    val id: String,
    val version: String,
    val name: String,
    val description: String? = null,
    val logo: String? = null,
    val background: String? = null,
    val contactEmail: String? = null,
    val resources: List<ManifestResource> = emptyList(),
    val types: List<String> = emptyList(),
    val catalogs: List<ManifestCatalog> = emptyList(),
    val idPrefixes: List<String>? = null,
    val behaviorHints: ManifestBehaviorHints? = null,
    /**
     * The add-ons this one already asks for the viewer, as published:
     * `[{id, transportUrlSha256}]`. Kept raw, so a malformed entry is skipped
     * by [com.lastprojects.halo.device.providedAddons] instead of failing the
     * whole manifest.
     */
    val providedAddons: JsonElement? = null,
)

/**
 * The fields every browsable entry carries, whether it came from a catalog row
 * or a full meta lookup — poster grids and cards accept either.
 */
interface MetaCard {
    val id: String
    val type: String
    val name: String
    val poster: String?
    val background: String?
    val logo: String?
    val description: String?
    val releaseInfo: String?
    val imdbRating: String?
    val genres: List<String>

    /** The title's IMDb id when the addon names titles by its own (TMDB does, and sends this beside it). */
    val imdbId: String? get() = null

    /**
     * Addon-declared card aspect ("square", "poster", "landscape"). Deliberately
     * a plain string: an unrecognised shape must fall back to the default, not
     * fail the whole catalog the way an enum would.
     */
    val posterShape: String?

    val behaviorHints: MetaBehaviorHints?
}

@Serializable
data class MetaBehaviorHints(
    /**
     * The video a film plays as when that differs from its id. The TMDB addon
     * lists films under its own `tmdb:` ids, which stream addons do not know,
     * and names the IMDb id to play instead, as Stremio honours.
     */
    val defaultVideoId: String? = null,
)

/**
 * The video id a film's sources, progress and download are looked up by: the
 * addon's `defaultVideoId` when it names one, else the title's own id.
 */
val MetaCard.movieVideoId: String
    get() = behaviorHints?.defaultVideoId?.trim()?.takeIf { it.isNotEmpty() } ?: id

/**
 * Whether a film can be played from its card as it is: its id is already the
 * one stream addons look up (IMDb), or the card names the video. Otherwise the
 * title page, which loads the full meta and its hint, is the way in.
 */
val MetaCard.playableFromPreview: Boolean
    get() = id.startsWith("tt") || movieVideoId != id

@Serializable
data class MetaPreview(
    override val id: String,
    override val type: String,
    override val name: String,
    override val poster: String? = null,
    override val posterShape: String? = null,
    override val background: String? = null,
    override val logo: String? = null,
    override val description: String? = null,
    override val releaseInfo: String? = null,
    override val imdbRating: String? = null,
    override val genres: List<String> = emptyList(),
    override val behaviorHints: MetaBehaviorHints? = null,
    @SerialName("imdb_id") override val imdbId: String? = null,
    /**
     * Search only: this title's poster link was tried and its host has no
     * such image, so search ranks it as a title without artwork. Never sent
     * or stored.
     */
    @Transient val posterMissing: Boolean = false,
) : MetaCard

@Serializable
data class MetaVideo(
    val id: String,
    val title: String? = null,
    /** Cinemeta populates this instead of [title]; read both through [displayTitle]. */
    val name: String? = null,
    val released: String? = null,
    val thumbnail: String? = null,
    val overview: String? = null,
    val season: Int? = null,
    val episode: Int? = null,
) {
    val displayTitle: String?
        get() = title ?: name
}

@Serializable
data class MetaDetail(
    override val id: String,
    override val type: String,
    override val name: String,
    override val poster: String? = null,
    override val posterShape: String? = null,
    override val background: String? = null,
    override val logo: String? = null,
    override val description: String? = null,
    override val releaseInfo: String? = null,
    override val imdbRating: String? = null,
    override val genres: List<String> = emptyList(),
    val videos: List<MetaVideo> = emptyList(),
    val runtime: String? = null,
    val language: String? = null,
    val country: String? = null,
    val awards: String? = null,
    val website: String? = null,
    val cast: List<String> = emptyList(),
    val director: List<String> = emptyList(),
    val writer: List<String> = emptyList(),
    override val behaviorHints: MetaBehaviorHints? = null,
    /** ISO date of the first release (Cinemeta), finer than [releaseInfo]'s year. */
    val released: String? = null,
    /** Local certificate such as `U/A 13+` (TMDB). */
    val ageRating: String? = null,
    /** YouTube trailers, as `{ ytId }` (Cinemeta, TMDB). */
    val trailerStreams: List<TrailerStream> = emptyList(),
    /** The older trailer list: `{ source: <YouTube id>, type: "Trailer" }`. */
    val trailers: List<LegacyTrailer> = emptyList(),
    /** Extras beyond the core spec; TMDB puts the cast with photos here. */
    @SerialName("app_extras")
    val appExtras: MetaExtras? = null,
) : MetaCard

@Serializable
data class TrailerStream(val title: String? = null, val ytId: String? = null)

@Serializable
data class LegacyTrailer(val source: String? = null, val type: String? = null)

@Serializable
data class MetaExtras(val cast: List<MetaPerson> = emptyList())

/** One credited person, as addons that send pictures (TMDB) describe them. */
@Serializable
data class MetaPerson(
    val name: String,
    /** The part played; absent for crew. */
    val character: String? = null,
    val photo: String? = null,
    /**
     * The person's TMDB id, which opens their person page: the server's
     * `tmdbId`, or the TMDB addon's own numeric `id` (a title's own cast
     * reaches the app as the addon sent it). Read through [castTmdbId].
     */
    val tmdbId: Long? = null,
    @SerialName("id") val addonId: JsonElement? = null,
) {
    /** A valid TMDB id for this person, or null: positive whole numbers only, the server's winning over the addon's. */
    val castTmdbId: Long?
        get() = tmdbId?.takeIf { it > 0 } ?: (addonId as? JsonPrimitive)
            ?.takeUnless { it.isString }?.content?.toDoubleOrNull()
            ?.takeIf { it > 0 && it <= 9_007_199_254_740_991.0 && it == floor(it) }?.toLong()
}

@Serializable
data class StreamBehaviorHints(
    /** Not directly playable in a browser (e.g. requires transcoding). */
    val notWebReady: Boolean = false,
    /** Streams sharing a bingeGroup keep the same source across episodes. */
    val bingeGroup: String? = null,
    val proxyHeaders: ProxyHeaders? = null,
    val filename: String? = null,
    val videoSize: Long? = null,
    val videoHash: String? = null,
)

@Serializable
data class ProxyHeaders(
    val request: Map<String, String> = emptyMap(),
    val response: Map<String, String> = emptyMap(),
)

@Serializable
data class Stream(
    /** Direct URL — the only source kind Halo plays (debrid/HTTP). */
    val url: String? = null,
    /** Torrent sources — recognised so they can be filtered out, never played. */
    val infoHash: String? = null,
    val fileIdx: Int? = null,
    val ytId: String? = null,
    val externalUrl: String? = null,
    val name: String? = null,
    val title: String? = null,
    val description: String? = null,
    val subtitles: List<Subtitle> = emptyList(),
    val behaviorHints: StreamBehaviorHints? = null,
    /**
     * Where a Halo server ranked this stream for the device the request
     * described (`{ rank, fit }`), across every addon of the answer. Kept raw
     * on purpose: an older server sends none and a server is untrusted input,
     * so a missing or malformed value must never fail the whole answer.
     * Read only through [com.lastprojects.halo.browse.readSourceRank].
     */
    val halo: JsonElement? = null,
) {
    /** Halo plays direct URLs only; everything else is listed nowhere. */
    val isPlayable: Boolean
        get() = !url.isNullOrBlank()
}

@Serializable
data class Subtitle(
    val id: String,
    val url: String,
    /** ISO 639-2 in practice (e.g. "eng", "ger"), but addons are not held to it. */
    val lang: String,
)

@Serializable
data class CatalogResponse(
    val metas: List<MetaPreview> = emptyList(),
    /**
     * How many entries the answer held before Halo dropped any (see
     * [withoutActions]), which is the offset an addon's `skip` counts in. Set
     * where the filtering happens, never read off the wire; null means
     * nothing was dropped, so [metas] is the whole answer.
     */
    @Transient val received: Int? = null,
) {
    /** The entries the addon sent, for the next page's `skip`. */
    val receivedCount: Int
        get() = received ?: metas.size
}

@Serializable
data class MetaResponse(
    val meta: MetaDetail,
)
