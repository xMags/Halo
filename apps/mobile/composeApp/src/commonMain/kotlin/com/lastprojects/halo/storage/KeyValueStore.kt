package com.lastprojects.halo.storage

/**
 * App-private key/value storage for non-secret device state.
 *
 * Deliberately a separate interface from the auth layer's secure storage
 * rather than a second instance of it. That one is backed by the Keychain and
 * its Android counterpart, chosen and audited for credentials; routing
 * ordinary app data through it would widen a posture that is meant to stay
 * narrow, and pay the Keychain's cost for data that does not need it.
 *
 * Implementations must be safe to call from any thread. Values are small
 * strings, so calls are synchronous.
 */
interface KeyValueStore {
    fun read(key: String): String?
    fun write(key: String, value: String)
    fun delete(key: String)
}

object StorageKeys {
    /**
     * Last settings payload seen from the server. The player applies subtitle
     * and audio preferences at creation time, so it needs an answer before the
     * network has one — an unreachable server must not silently mean defaults.
     */
    const val SettingsMirror = "halo.settings.v1"

    /**
     * Recent search terms. Deliberately not synced: whole-document
     * last-write-wins would let one device's list clobber another's, and
     * per-term sync is not worth a table for something this disposable.
     */
    const val SearchHistory = "halo.searchHistory.v1"

    /** Remembered subtitle selections, per video and per series. */
    const val SubtitleChoices = "halo.subtitleChoices.v1"

    /** Player framing on this device. It is intentionally not synced. */
    const val VideoFitMode = "halo.videoFitMode.v1"

    /** Light, dark or the device's own setting. Not synced: see [ThemeChoiceStore]. */
    const val ThemeChoice = "halo.theme.v1"

    /** Whether videos open where they were left. Not synced: see [PlaybackPreferencesStore]. */
    const val ResumePlayback = "halo.resumePlayback.v1"

    /** Whether the player shows the picture's quality. Not synced: see [PlaybackPreferencesStore]. */
    const val QualityBadge = "halo.qualityBadge.v1"

    /** The player's skip length in seconds. Not synced: see [PlaybackPreferencesStore]. */
    const val SeekStep = "halo.seekStep.v1"

    /**
     * This device's measured line speed in megabits per second, for ranking
     * sources. Not synced: each device has its own line. See [LineSpeedStore].
     */
    const val MeasuredLineSpeed = "halo.measuredLineMbps.v1"

    /**
     * Downloaded videos and their transfer state. Device-local of necessity:
     * it describes files on this device, so syncing it would tell another
     * device it holds media it has never seen.
     */
    const val Downloads = "halo.downloads.v1"

    /** URL-free download state. Resolved requests live only in a protected vault. */
    const val DownloadsV2 = "halo.downloads.v2"

    /** URL-free job identities reused if v1 migration is interrupted before v2 is durable. */
    const val DownloadsMigration = "halo.downloads.migration.v1"

    /**
     * The surround formats a TV's sound output accepted but never started,
     * with the output they failed on and when. Not synced: it describes this
     * device's HDMI chain. See the TV's `PassthroughFailures`.
     */
    const val TvPassthroughFailures = "halo.tv.passthroughFailures.v1"
}
