package com.lastprojects.halo.screens.player

import com.lastprojects.halo.PlaybackHost
import com.lastprojects.halo.api.AddonSubtitles
import com.lastprojects.halo.player.PlayerTrack
import com.lastprojects.halo.player.PlayerTracks
import com.lastprojects.halo.player.SubtitleFileException
import com.lastprojects.halo.storage.SubtitleChoice
import com.lastprojects.halo.storage.SubtitleChoiceKind
import com.lastprojects.halo.ui.languageCodeVariants
import com.lastprojects.halo.ui.languageLabel
import com.lastprojects.halo.ui.languageMatches
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock

/**
 * One subtitle an addon offered, in the shape the rail draws and the memory
 * records.
 *
 * [id] is scoped by addon because subtitle ids are only unique within the addon
 * that minted them, and two addons answering the same video with "1" is
 * ordinary. [subId] keeps the addon's own id, which is what a remembered choice
 * is re-found by.
 */
internal data class AddonSubtitleOption(
    val id: String,
    val addonId: String,
    val addonName: String,
    val lang: String,
    val subId: String,
    val url: String,
) {
    /** "English · os-en-6821194": what distinguishes two same-language results. */
    val detail: String get() = "${languageLabel(lang)} · $subId"

    /** Null when the URL does not name a format, which is not worth guessing at. */
    val format: String? get() = subtitleFileFormat(url)
}

/**
 * Formats are read off the URL's extension rather than fetched, because the
 * badge exists before anything is downloaded. Query strings are stripped first:
 * a signed URL ends in a signature, not a file name.
 */
internal fun subtitleFileFormat(url: String): String? {
    val path = url.substringBefore('?').substringBefore('#')
    val extension = path.substringAfterLast('/', "").substringAfterLast('.', "")
    return when (extension.lowercase()) {
        "srt" -> "SRT"
        "vtt", "webvtt" -> "VTT"
        "ass", "ssa" -> "ASS"
        "sub" -> "SUB"
        else -> null
    }
}

/**
 * The file's own subtitle tracks, which is what the rail lists under "IN THIS
 * FILE".
 *
 * An addon subtitle becomes an engine track once it is added, under its option
 * id as the title, and it already has its row among the addon results. Listing
 * it here too would show the same subtitle twice. Other added tracks, such as
 * a download's own subtitle, have no row elsewhere and stay.
 */
internal fun inFileSubtitleTracks(
    tracks: List<PlayerTrack>,
    addonSubtitles: List<AddonSubtitleOption>,
): List<PlayerTrack> {
    if (addonSubtitles.isEmpty()) return tracks
    val addonIds = addonSubtitles.mapTo(HashSet()) { it.id }
    return tracks.filterNot { it.external && it.label in addonIds }
}

/** What the SUBTITLES chip reads, and the format beside it. */
internal data class SubtitleChipText(val value: String, val badge: String?)

/**
 * The chip names the subtitle being shown the way the rail does.
 *
 * An addon subtitle is named by its language and the format its URL names,
 * because the engine knows it only as an added file: its track carries the
 * option id as a title and whatever codec mpv detected. Anything else reads the
 * engine's selected track. The format sits beside the value so ellipsising a
 * long track name cannot hide it.
 */
internal fun subtitleChipText(
    tracks: PlayerTracks,
    addonSubtitles: List<AddonSubtitleOption>,
    selectedAddonId: String?,
): SubtitleChipText {
    val addon = selectedAddonId?.let { id -> addonSubtitles.firstOrNull { it.id == id } }
    if (addon != null) {
        return SubtitleChipText(value = languageLabel(addon.lang), badge = addon.format?.let { ".$it" })
    }
    val selected = tracks.subtitles.firstOrNull { it.id == tracks.selectedSubtitleId }
        ?: return SubtitleChipText(value = "Off", badge = null)
    return SubtitleChipText(
        value = selected.language ?: selected.label,
        badge = subtitleBadge(selected.codec)?.let { ".$it" },
    )
}

/** Addon results that are all in one language, under the name of that language. */
internal data class SubtitleLanguageGroup(
    val language: String,
    val options: List<AddonSubtitleOption>,
)

/**
 * Addon results folded into one row per language.
 *
 * A popular film comes back with twenty-odd results, nearly all of them the
 * same language and told apart only by an id, and a flat list of those is a
 * scroll with nothing to aim at. Folded, the choice a viewer is actually making
 * comes first — which language — and the rail is a handful of rows again.
 *
 * Grouped by the displayed name rather than the code the addon sent, so the
 * codes the label map treats as one language ("chi" and "zho", "ger" and "deu")
 * land in one group: two headers both reading Chinese is a list a viewer has to
 * open twice to learn they are the same thing. A code the map does not know is
 * its own group under the code itself, which is honest — nothing here can tell
 * whether an unknown code is a language it already has.
 *
 * Ordered the way someone hunting for a subtitle scans: the language they said
 * they prefer, then whichever has the most on offer, then alphabetically so the
 * order cannot depend on the order addons happened to answer in. Results keep
 * their original order inside a group, which is the addon's own ranking.
 */
internal fun subtitleLanguageGroups(
    options: List<AddonSubtitleOption>,
    preferredLang: String?,
    /** The second language, which follows the first when there is one. */
    secondaryLang: String? = null,
): List<SubtitleLanguageGroup> {
    if (options.isEmpty()) return emptyList()
    val wanted = wantedSubtitleLanguages(preferredLang, secondaryLang).map(::languageLabel)
    return options
        .groupBy { languageLabel(it.lang) }
        .map { (language, group) -> SubtitleLanguageGroup(language, group) }
        .sortedWith(
            compareBy(
                { wanted.indexOf(it.language).let { rank -> if (rank < 0) wanted.size else rank } },
                { -it.options.size },
                { it.language },
            ),
        )
}

/**
 * Which groups a freshly opened rail shows the contents of: the one holding the
 * current choice, so a viewer can see what is playing without hunting for it,
 * and otherwise the first, which is their language or the richest list.
 *
 * Everything else stays folded. That is the point of folding: a rail that opens
 * with every group expanded is the flat list again.
 */
internal fun defaultExpandedSubtitleLanguages(
    groups: List<SubtitleLanguageGroup>,
    selectedAddonId: String?,
): Set<String> {
    if (groups.isEmpty()) return emptySet()
    val holdingSelection = groups.firstOrNull { group ->
        group.options.any { it.id == selectedAddonId }
    }
    return setOf((holdingSelection ?: groups.first()).language)
}

internal fun addonSubtitleOptions(results: List<AddonSubtitles>): List<AddonSubtitleOption> =
    results.flatMap { group ->
        group.subtitles.map { subtitle ->
            AddonSubtitleOption(
                id = "${group.addon.id}:${subtitle.id}",
                addonId = group.addon.id,
                addonName = group.addon.name,
                lang = subtitle.lang,
                subId = subtitle.id,
                url = subtitle.url,
            )
        }
    }

/**
 * What to show when playback starts.
 *
 * [Unchanged] is a real outcome and not a failure: with nothing remembered and
 * no preferred language, the engine's own automatic selection is a better
 * answer than anything this could impose.
 */
internal sealed interface SubtitleSelection {
    data object Unchanged : SubtitleSelection
    data object Off : SubtitleSelection
    data class Embedded(val trackId: String) : SubtitleSelection
    data class External(val option: AddonSubtitleOption) : SubtitleSelection
}

/**
 * Whether the one-time subtitle restore for the item on screen may run now.
 *
 * It runs once, so it has to wait for the inputs its choice is made between:
 * this item's own tracks and the addon results that will stand. The tracks
 * are this item's only once the playback owner describes this item
 * ([ownState]; it may still be describing the previous one) and the engine
 * has opened its file ([opened]). Before that the track list is empty or
 * still filling, and a remembered in-file track would resolve to an addon
 * result or to nothing, with the one claim spent. The addon results that
 * will stand are the hash-matched ones whenever the source can be hashed, so
 * the restore waits for the hashing to settle ([fingerprintSettled]) and then
 * for the query that follows from it to answer. Run on the name-based answer that
 * usually arrives first, a remembered addon subtitle from a hash-matched list
 * is often missing and the restore falls back to the language alone.
 *
 * [addonSubtitlesKnown] means the query has answered, with results or with an
 * error, which is not the same as not fetching: the query starts out as an
 * empty result that is not fetching yet.
 */
internal fun subtitleSelectionMayRun(
    ownState: Boolean,
    opened: Boolean,
    alreadyApplied: Boolean,
    fingerprintSettled: Boolean,
    addonSubtitlesFetching: Boolean,
    addonSubtitlesKnown: Boolean,
    hasEmbeddedSubtitles: Boolean,
    hasAddonSubtitles: Boolean,
    /** A download's own subtitle is still to be put on. */
    savedSubtitlePending: Boolean = false,
): Boolean {
    if (!ownState || !opened || alreadyApplied) return false
    // Chosen after the saved subtitle is sent, so a choice of the viewer's
    // that replaces it reaches the engine after it, not before.
    if (savedSubtitlePending) return false
    if (!fingerprintSettled) return false
    if (addonSubtitlesFetching || !addonSubtitlesKnown) return false
    return hasEmbeddedSubtitles || hasAddonSubtitles
}

/**
 * Restores what the viewer last chose for this video, falling back to language
 * when the exact track is gone.
 *
 * The fallback is the whole point of remembering a language alongside an id: a
 * different release of the next episode has different track ids and different
 * addon results, and "the English one" is what was actually meant.
 *
 * [preferredLang] applies only when nothing was remembered. It is a standing
 * preference, not a decision about this video, which is why choosing it here
 * must never be written back as one.
 */
internal fun resolveSubtitleSelection(
    remembered: SubtitleChoice?,
    tracks: PlayerTracks,
    addonSubtitles: List<AddonSubtitleOption>,
    preferredLang: String?,
    /** Used when nothing speaks [preferredLang]; ignored without one, as on the desktop. */
    secondaryLang: String? = null,
    /**
     * A download's own subtitle has been put on. It is the first choice: a
     * language preference or an addon result does not replace it, only what
     * the viewer chose themselves (off, or a track in the file).
     */
    savedSubtitle: Boolean = false,
): SubtitleSelection {
    if (remembered == null) {
        if (savedSubtitle) return SubtitleSelection.Unchanged
        return preferredSelection(tracks, addonSubtitles, wantedSubtitleLanguages(preferredLang, secondaryLang))
    }

    return when (remembered.kind) {
        SubtitleChoiceKind.Off -> SubtitleSelection.Off

        SubtitleChoiceKind.Embedded -> {
            // A name alone ("Full", "Forced") is shared across languages: it
            // counts only in the remembered language, when there is one.
            val exact = tracks.subtitles.firstOrNull {
                it.label == remembered.trackName &&
                    (remembered.lang.isNullOrBlank() || it.matches(remembered.lang))
            }
            val byLanguage = tracks.subtitles.firstOrNull { it.matches(remembered.lang) }
            (exact ?: byLanguage)?.let { SubtitleSelection.Embedded(it.id) }
                // The remembered track is not in this file. Its language may
                // still be, from an addon.
                ?: addonSubtitles.firstOrNull { it.matches(remembered.lang) }
                    ?.let { SubtitleSelection.External(it) }
                ?: SubtitleSelection.Unchanged
        }

        // A downloaded subtitle is restored the same way as an external one
        // here: this screen has no on-disk copies, so the addon result for the
        // same language is the closest true answer.
        SubtitleChoiceKind.External,
        SubtitleChoiceKind.Downloaded,
        -> {
            val exact = findRememberedAddonSubtitle(remembered, addonSubtitles)
            val byLanguage = addonSubtitles.firstOrNull { it.matches(remembered.lang) }
            (exact ?: byLanguage)?.let { SubtitleSelection.External(it) }
                // The saved subtitle is what an addon choice became for a download.
                ?: if (savedSubtitle) {
                    SubtitleSelection.Unchanged
                } else {
                    tracks.subtitles.firstOrNull { it.matches(remembered.lang) }
                        ?.let { SubtitleSelection.Embedded(it.id) }
                        ?: SubtitleSelection.Unchanged
                }
        }
    }
}

/**
 * In-file tracks win over addon results at equal language: they are already
 * present, already timed to this file, and cost no request.
 */
private fun preferredSelection(
    tracks: PlayerTracks,
    addonSubtitles: List<AddonSubtitleOption>,
    wanted: List<String>,
): SubtitleSelection {
    // The first language anywhere beats the second in the file.
    for (lang in wanted) {
        tracks.subtitles.firstOrNull { it.matches(lang) }?.let { return SubtitleSelection.Embedded(it.id) }
        addonSubtitles.firstOrNull { it.matches(lang) }?.let { return SubtitleSelection.External(it) }
    }
    return SubtitleSelection.Unchanged
}

/**
 * The subtitle languages the viewer asked for, most wanted first: the
 * preferred one, then the second. Nothing without a preferred one, since the
 * second only stands in for it, as on the desktop.
 */
internal fun wantedSubtitleLanguages(preferred: String?, secondary: String?): List<String> {
    val first = preferred?.takeIf { it.isNotBlank() } ?: return emptyList()
    val second = secondary?.takeIf { it.isNotBlank() && !languageMatches(it, first) }
    return listOfNotNull(first, second)
}

/**
 * Whether a subtitle in [lang] is listed when the viewer chose to see their
 * languages only. Always when that is off or nothing is wanted, when it is
 * the one on, when it has no language tag (it may be the only one, or the
 * forced one), and when the viewer asked to see everything for this file.
 */
internal fun subtitleListed(
    lang: String?,
    selected: Boolean,
    wanted: List<String>,
    preferredOnly: Boolean,
    showAll: Boolean,
): Boolean {
    if (!preferredOnly || showAll || selected || wanted.isEmpty() || lang.isNullOrBlank()) return true
    return wanted.any { languageMatches(lang, it) }
}

/** What the viewer just picked, in the form the store keeps it. */
internal fun embeddedChoice(track: PlayerTrack): SubtitleChoice = SubtitleChoice(
    kind = SubtitleChoiceKind.Embedded,
    lang = track.language,
    trackName = track.label,
)

internal fun externalChoice(option: AddonSubtitleOption): SubtitleChoice = SubtitleChoice(
    kind = SubtitleChoiceKind.External,
    lang = option.lang,
    subId = option.subId,
    addonId = option.addonId,
)

/**
 * The addon result [remembered] names: the one from the same addon with the
 * same id, else, for a choice remembered without its addon, the only result
 * with that id. None when nothing matches, or a bare id matches more than one,
 * since two addons can give the same id to different subtitles.
 */
internal fun findRememberedAddonSubtitle(
    remembered: SubtitleChoice,
    offered: List<AddonSubtitleOption>,
): AddonSubtitleOption? {
    val subId = remembered.subId?.takeIf { it.isNotEmpty() } ?: return null
    remembered.addonId?.let { addonId ->
        return offered.firstOrNull { it.addonId == addonId && it.subId == subId }
    }
    return offered.filter { it.subId == subId }.singleOrNull()
}

internal val OffChoice = SubtitleChoice(kind = SubtitleChoiceKind.Off)

/**
 * Language codes arrive from addons and from track metadata, and the two do not
 * agree on spelling: ISO 639-2 has both a bibliographic and a terminological
 * code for several languages, and some addons send the two-letter form.
 */
private fun PlayerTrack.matches(lang: String?): Boolean =
    languageMatches(language, lang)

private fun AddonSubtitleOption.matches(other: String?): Boolean = languageMatches(lang, other)

/**
 * Puts a resolved selection into effect.
 *
 * The shipping screen resolves external URLs through [ExternalSubtitleSelectionCoordinator]
 * first. This helper therefore receives external selections only when their URL
 * is already safe for the engine, such as a local file in a test or harness.
 */
internal suspend fun applySubtitleSelection(
    selection: SubtitleSelection,
    playback: PlaybackHost,
    onAddonSelected: (String?) -> Unit,
) {
    when (selection) {
        SubtitleSelection.Unchanged -> Unit
        SubtitleSelection.Off -> {
            onAddonSelected(null)
            playback.selectSubtitleTrack(null)
        }
        is SubtitleSelection.Embedded -> {
            onAddonSelected(null)
            playback.selectSubtitleTrack(selection.trackId)
        }
        is SubtitleSelection.External -> {
            playback.addSubtitle(
                selection.option.url,
                title = selection.option.id,
                lang = selection.option.lang,
            )
            onAddonSelected(selection.option.id)
        }
    }
}

/**
 * A monotonically increasing claim for external subtitle loads.
 *
 * Downloads can finish out of order. Only the newest attempt may reach libmpv
 * or update selection memory, even if an older HTTP client ignores cancellation.
 */
internal class ExternalSubtitleSelectionCoordinator {
    private var latestAttempt = 0L
    private val commitMutex = Mutex()

    fun begin(): Long {
        latestAttempt += 1L
        return latestAttempt
    }

    fun supersede() {
        latestAttempt += 1L
    }

    fun currentAttempt(): Long = latestAttempt

    suspend fun load(
        attempt: Long,
        resolve: suspend () -> String,
        addToPlayer: suspend (String) -> Unit,
        onLoaded: () -> Unit = {},
    ): Boolean {
        val localFile = resolve()
        return commitMutex.withLock {
            if (attempt != latestAttempt) return@withLock false
            addToPlayer(localFile)
            if (attempt != latestAttempt) return@withLock false
            onLoaded()
            true
        }
    }
}

internal fun subtitleLoadErrorMessage(failure: Throwable): String =
    (failure as? SubtitleFileException)?.message ?: "This subtitle could not be loaded."

internal fun subtitleCacheIdentity(context: PlaybackContext, option: AddonSubtitleOption): String =
    listOf(context.itemId, context.videoId, option.addonId, option.subId).joinToString("|")

/**
 * The audio languages the engine tries in order: every spelling of the
 * preferred one, then of the second. Nothing without a preferred one, so the
 * file's own default plays.
 */
internal fun preferredAudioCodes(preferred: String?, secondary: String?): List<String> {
    val first = preferred?.takeIf { it.isNotBlank() } ?: return emptyList()
    val second = secondary?.takeIf { it.isNotBlank() }?.let(::languageCodeVariants).orEmpty()
    return (languageCodeVariants(first) + second).distinct()
}
