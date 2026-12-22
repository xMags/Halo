package com.lastprojects.halo.api

import kotlinx.serialization.KSerializer
import kotlinx.serialization.Serializable
import kotlinx.serialization.Transient
import kotlinx.serialization.encoding.Decoder
import kotlinx.serialization.encoding.Encoder
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.booleanOrNull
import kotlinx.serialization.json.contentOrNull
import kotlinx.serialization.json.doubleOrNull
import kotlinx.serialization.json.intOrNull
import com.lastprojects.halo.browse.StreamRankingInput

/**
 * DTOs owned by the Halo API itself (as opposed to the addon protocol).
 * Timestamps are Unix milliseconds.
 *
 * Server-side validation these must respect on the way out, because a single
 * bad row rejects the whole batch with 400:
 *  - `poster` must parse as a URL when present — omit it rather than sending
 *    a blank or relative value from an addon meta.
 *  - `name` must be 1..512 characters.
 *  - timestamps must be positive integers.
 */

@Serializable
data class AddonEntry(
    /**
     * Opaque server-assigned id; resolution endpoints are addressed by it.
     * Stable while the addon stays installed.
     */
    val id: String,
    /**
     * Absent on global entries for non-admin callers: transport URLs can embed
     * secrets (e.g. debrid API keys), so only the opaque id leaves the server.
     */
    val transportUrl: String? = null,
    val manifest: Manifest,
    val position: Int,
    /**
     * True when the server has already stripped this entry's catalogs from
     * [manifest] on the wire. Nothing needs filtering client-side; the flag
     * only lets settings tell "hidden" apart from "has no catalogs".
     */
    val hideCatalogs: Boolean = false,
    /**
     * Set on a personal entry whose transport URL a global entry also uses.
     * The global copy answers for everyone, so the server skips this one when
     * resolving and clients leave it out of [AddonsResponse.effective]; it
     * stays installed and comes back into use if the global entry is removed.
     */
    val providedGlobally: Boolean = false,
    /**
     * Halo without an account only: set with [providedGlobally] when another
     * installed add-on provides this one (its manifest's `providedAddons`),
     * and names that add-on, for display.
     */
    val providedBy: String? = null,
)

@Serializable
data class AddonsResponse(
    val global: List<AddonEntry> = emptyList(),
    val user: List<AddonEntry> = emptyList(),
) {
    /**
     * Resolution order: global addons first, then the caller's own, without
     * personal copies of a global addon. Listing both would put every one of
     * that addon's catalogs on Home twice.
     */
    val effective: List<AddonEntry>
        get() = global + user.filterNot { it.providedGlobally }

    /**
     * [effective] as this viewer uses it: without the add-ons they turned off
     * ([UserSettings.disabledAddons]), and with the catalogs of the add-ons for
     * everyone they took off Home ([UserSettings.hiddenGlobalCatalogs]) left
     * out, as the server leaves out the catalogs of an add-on hidden on its
     * own entry.
     */
    fun effective(hiddenGlobalCatalogs: Set<String>, disabledAddons: Set<String> = emptySet()): List<AddonEntry> {
        val inUse = effective.withoutTurnedOff(disabledAddons)
        // Only ids of entries for everyone count: the viewer's own are hidden on the entry.
        val hidden = global.mapTo(HashSet()) { it.id }.apply { retainAll(hiddenGlobalCatalogs) }
        if (hidden.isEmpty()) return inUse
        return inUse.map { entry ->
            if (entry.id in hidden) entry.copy(manifest = entry.manifest.copy(catalogs = emptyList())) else entry
        }
    }
}

@Serializable
data class Me(
    val id: String,
    val username: String,
    /**
     * Computed server-side per request (OIDC groups claim / local column) and
     * never derived from the token — admin UI gates on this alone.
     */
    val isAdmin: Boolean,
    val createdAt: Long,
    /** The account's tier (`premium`) from a server that has tiers; null otherwise. */
    val plan: String? = null,
    /**
     * Fingerprint of the account's profile picture, served by `/auth/avatar`;
     * null when there is none or the server keeps no pictures. It changes
     * exactly when the picture does, so the picture is cached by it.
     */
    val avatarVersion: String? = null,
)

@Serializable
data class LibraryItem(
    /** `"${type}:${metaId}"`, e.g. "movie:tt0111161". */
    val id: String,
    val type: String,
    val name: String,
    val poster: String? = null,
    val addedAt: Long,
    /** Soft delete, so a removal syncs instead of being resurrected by a stale device. */
    val removedAt: Long? = null,
    /** Client-set; the server keeps whichever write is newest. */
    val updatedAt: Long,
) {
    val isRemoved: Boolean
        get() = removedAt != null
}

@Serializable
data class WatchState(
    /** Meta id for movies, video id (e.g. "tt0944947:1:2") for episodes. */
    val videoId: String,
    /** Library item id this video belongs to. */
    val itemId: String,
    /** Fractional seconds — the server validates a minimum, not an integer. */
    val positionSec: Double,
    val durationSec: Double,
    val watched: Boolean,
    /** Denormalised display fields, per-row last-write-wins like the rest. */
    val name: String? = null,
    val poster: String? = null,
    /**
     * Set when the video was removed from the watch history: the row is then a
     * tombstone, kept so the removal wins over stale copies. Servers never send
     * one, and playing the video again writes a newer row without it.
     */
    val removedAt: Long? = null,
    val updatedAt: Long,
)

/**
 * Per-addon knobs, sent separately from the addon list so that list stays a
 * plain array of transport URLs.
 */
@Serializable
internal data class AddonPatch(val hideCatalogs: Boolean)

/** Identifies which effective addon a resolution result came from. */
@Serializable
data class AddonSource(
    val id: String,
    val name: String,
)

/** Per-addon failure surfaced by the fan-out endpoints (never a stack trace). */
@Serializable
data class AddonError(
    val id: String,
    /** Legacy compatibility field. New servers guarantee sanitized text. */
    val message: String,
    /** Optional so this client remains compatible with older Halo servers. */
    val name: String? = null,
    val code: String? = null,
    val status: Int? = null,
)

@Serializable
data class AddonStreams(
    val addon: AddonSource,
    val streams: List<Stream> = emptyList(),
)

@Serializable
data class StreamsResult(
    val results: List<AddonStreams> = emptyList(),
    val errors: List<AddonError> = emptyList(),
    /**
     * The normalized ranking input this answer was asked for, which a server
     * ranked the streams' `halo` for. Set by the account client, never read
     * off the wire; null when nobody ranked the answer (the device backend),
     * so the sources page ranks it itself.
     */
    @Transient val rankedFor: StreamRankingInput? = null,
    /** Why the server's own sources are left out now. */
    @Serializable(with = PlaybackNoticeSerializer::class) val notice: PlaybackNotice? = null,
)

@Serializable
data class AddonSubtitles(
    val addon: AddonSource,
    val subtitles: List<Subtitle> = emptyList(),
)

@Serializable
data class SubtitlesResult(
    val results: List<AddonSubtitles> = emptyList(),
    val errors: List<AddonError> = emptyList(),
    /** True only when a videoHash was sent, i.e. results are exact matches. */
    val hashMatched: Boolean = false,
)

/**
 * `video` null = nothing follows (series over, unknown episode, or unaired).
 * `stream` null = no same-addon bingeGroup match, so the caller should fall
 * back to the stream picker rather than autoplaying something unrelated.
 */
@Serializable
data class NextEpisodeResult(
    val video: MetaVideo? = null,
    val stream: Stream? = null,
    /** Why the server cannot play the next episode now. */
    @Serializable(with = PlaybackNoticeSerializer::class) val notice: PlaybackNotice? = null,
)

/** Player framing preference. Unknown wire values read as null, not a failure. */
enum class VideoFitMode(val wire: String) {
    Cover("cover"),
    Contain("contain"),
    ;

    companion object {
        fun fromWire(value: String?): VideoFitMode? = entries.firstOrNull { it.wire == value }
    }
}

/** Subtitle text colour. Unknown wire values read as null, not a failure. */
enum class SubtitleColor(val wire: String) {
    White("white"),
    Yellow("yellow"),
    Grey("grey"),
    ;

    companion object {
        fun fromWire(value: String?): SubtitleColor? = entries.firstOrNull { it.wire == value }
    }
}

/** Subtitle outline weight. Unknown wire values read as null, not a failure. */
enum class SubtitleOutline(val wire: String) {
    None("none"),
    Thin("thin"),
    Normal("normal"),
    Thick("thick"),
    ;

    companion object {
        fun fromWire(value: String?): SubtitleOutline? = entries.firstOrNull { it.wire == value }
    }
}

/**
 * Synced user preferences, held as the raw JSON object rather than a typed
 * record.
 *
 * This is deliberate and load-bearing. The server validates known fields but
 * stores the blob with unknown ones intact (`.passthrough()`), precisely so a
 * client that predates a setting cannot delete it. Decoding into a fixed
 * Kotlin class would drop unknown keys on read and omit them on the next
 * write — silently destroying preferences written by the desktop client or a
 * newer build. Keeping the object whole and patching keys individually is what
 * preserves that guarantee.
 *
 * Typed accessors read tolerantly: a value of the wrong JSON type reads as
 * null and the caller falls back to its default, rather than failing.
 */
/** The synced settings key of [UserSettings.hiddenGlobalCatalogs]. */
private const val HiddenGlobalCatalogsKey = "hiddenGlobalCatalogs"

/** The synced settings key of [UserSettings.disabledAddons]. */
private const val DisabledAddonsKey = "disabledAddons"

/** As many ids as the server accepts in [UserSettings.disabledAddons]. */
private const val MaxDisabledAddons = 200

@Serializable(with = UserSettingsSerializer::class)
data class UserSettings(val raw: JsonObject = EmptySettings) {
    val preferredAudioLang: String? get() = string("preferredAudioLang")
    val preferredSubtitleLang: String? get() = string("preferredSubtitleLang")

    /** Audio language used when no track speaks [preferredAudioLang]. */
    val secondaryAudioLang: String? get() = string("secondaryAudioLang")

    /** Subtitle language used when none in [preferredSubtitleLang] is found. */
    val secondarySubtitleLang: String? get() = string("secondarySubtitleLang")

    /** List add-on subtitles in the preferred and secondary languages only; unset = off. */
    val subtitlePreferredOnly: Boolean? get() = boolean("subtitlePreferredOnly")
    val videoFitMode: VideoFitMode? get() = VideoFitMode.fromWire(string("videoFitMode"))
    val subtitleScalePercent: Int? get() = int("subtitleScalePercent")
    val subtitleFontFamily: String? get() = string("subtitleFontFamily")
    val subtitleOutline: SubtitleOutline? get() = SubtitleOutline.fromWire(string("subtitleOutline"))
    val subtitleShadow: Boolean? get() = boolean("subtitleShadow")

    /** Subtitle text colour; unset = white. */
    val subtitleColor: SubtitleColor? get() = SubtitleColor.fromWire(string("subtitleColor"))

    /** A dark box behind the subtitle text; unset = off. */
    val subtitleBackground: Boolean? get() = boolean("subtitleBackground")

    /** How far the subtitle line is raised, in percent of the picture's height (0 to 30); unset = 0. */
    val subtitlePositionPercent: Int? get() = int("subtitlePositionPercent")
    val playbackRate: Double? get() = double("playbackRate")
    val autoplayNextEpisode: Boolean? get() = boolean("autoplayNextEpisode")

    /**
     * The language Home's language rows (TMDB's "Language" row) are asked for,
     * as the row names it ("Hindi"); null leaves each row on its own default.
     */
    val catalogLanguage: String? get() = string("catalogLanguage")

    /**
     * The add-ons for everyone whose catalogs this viewer has taken off Home,
     * by their entry ids. The viewer's own choice, synced with the rest of
     * these settings: the add-on itself stays as the server has it.
     */
    val hiddenGlobalCatalogs: Set<String> get() = stringSet(HiddenGlobalCatalogsKey)

    /**
     * The add-ons this viewer turned off for themselves, by entry id: of
     * add-ons for everyone and of their own (see DisabledAddons.kt).
     */
    val disabledAddons: Set<String> get() = stringSet(DisabledAddonsKey)

    fun withPreferredAudioLang(value: String?) = put("preferredAudioLang", value?.let(::JsonPrimitive))

    fun withPreferredSubtitleLang(value: String?) = put("preferredSubtitleLang", value?.let(::JsonPrimitive))

    fun withSecondaryAudioLang(value: String?) = put("secondaryAudioLang", value?.let(::JsonPrimitive))

    fun withSecondarySubtitleLang(value: String?) = put("secondarySubtitleLang", value?.let(::JsonPrimitive))

    fun withSubtitlePreferredOnly(value: Boolean?) = put("subtitlePreferredOnly", value?.let(::JsonPrimitive))

    fun withVideoFitMode(value: VideoFitMode?) = put("videoFitMode", value?.let { JsonPrimitive(it.wire) })

    fun withSubtitleScalePercent(value: Int?) = put("subtitleScalePercent", value?.let(::JsonPrimitive))

    fun withSubtitleFontFamily(value: String?) = put("subtitleFontFamily", value?.let(::JsonPrimitive))

    fun withSubtitleOutline(value: SubtitleOutline?) = put("subtitleOutline", value?.let { JsonPrimitive(it.wire) })

    fun withSubtitleShadow(value: Boolean?) = put("subtitleShadow", value?.let(::JsonPrimitive))

    fun withSubtitleColor(value: SubtitleColor?) = put("subtitleColor", value?.let { JsonPrimitive(it.wire) })

    fun withSubtitleBackground(value: Boolean?) = put("subtitleBackground", value?.let(::JsonPrimitive))

    fun withSubtitlePositionPercent(value: Int?) = put("subtitlePositionPercent", value?.let(::JsonPrimitive))

    fun withPlaybackRate(value: Double?) = put("playbackRate", value?.let(::JsonPrimitive))

    fun withAutoplayNextEpisode(value: Boolean?) = put("autoplayNextEpisode", value?.let(::JsonPrimitive))

    fun withCatalogLanguage(value: String?) = put("catalogLanguage", value?.let(::JsonPrimitive))

    /** Takes the add-on for everyone with entry id [addonId] off Home for this viewer ([hidden]), or puts it back. */
    fun withGlobalCatalogsHidden(addonId: String, hidden: Boolean): UserSettings {
        val next = if (hidden) hiddenGlobalCatalogs + addonId else hiddenGlobalCatalogs - addonId
        return put(HiddenGlobalCatalogsKey, next.takeIf { it.isNotEmpty() }?.let { ids -> JsonArray(ids.map(::JsonPrimitive)) })
    }

    /** Turns the add-on with entry id [addonId] off for this viewer ([disabled]), or back on. */
    fun withAddonDisabled(addonId: String, disabled: Boolean): UserSettings {
        val next = if (disabled) disabledAddons + addonId else disabledAddons - addonId
        // The server refuses a longer list; the oldest ids are likely of add-ons long gone.
        val kept = next.toList().takeLast(MaxDisabledAddons)
        return put(DisabledAddonsKey, kept.takeIf { it.isNotEmpty() }?.let { ids -> JsonArray(ids.map(::JsonPrimitive)) })
    }

    /** A list of strings under [key], skipping values of another type. */
    private fun stringSet(key: String): Set<String> =
        (raw[key] as? JsonArray)
            ?.mapNotNullTo(LinkedHashSet()) { (it as? JsonPrimitive)?.takeIf { value -> value.isString }?.content }
            .orEmpty()

    /** Sets [key], or removes it when [value] is null. Every other key survives untouched. */
    private fun put(key: String, value: JsonElement?): UserSettings =
        UserSettings(JsonObject(if (value == null) raw.minus(key) else raw.plus(key to value)))

    private fun primitive(key: String): JsonPrimitive? = raw[key] as? JsonPrimitive

    private fun string(key: String): String? = primitive(key)?.contentOrNull

    private fun int(key: String): Int? = primitive(key)?.intOrNull

    private fun double(key: String): Double? = primitive(key)?.doubleOrNull

    private fun boolean(key: String): Boolean? = primitive(key)?.booleanOrNull

    companion object {
        val EmptySettings = JsonObject(emptyMap())
        val Empty = UserSettings()
    }
}

internal object UserSettingsSerializer : KSerializer<UserSettings> {
    private val delegate = JsonObject.serializer()

    override val descriptor = delegate.descriptor

    override fun deserialize(decoder: Decoder): UserSettings = UserSettings(delegate.deserialize(decoder))

    override fun serialize(encoder: Encoder, value: UserSettings) = delegate.serialize(encoder, value.raw)
}

@Serializable
data class SettingsPayload(
    val value: UserSettings = UserSettings.Empty,
    /** Client-set; the server keeps whichever write is newest. */
    val updatedAt: Long,
)
