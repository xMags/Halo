package com.lastprojects.halo.player

data class MediaItem(
    val id: String,
    val title: String,
    val url: String,
    /** Request headers the source needs, already checked ([playbackHeaders]). Empty for a file on the device. */
    val headers: Map<String, String> = emptyMap(),
)

data class PlayerTrack(
    val id: String,
    val label: String,
    val language: String? = null,
    /** mpv/FFmpeg codec name, for example `aac`, `ass` or `hdmv_pgs_subtitle`. */
    val codec: String? = null,
    /** Decoded audio channel count. Null for subtitles and unreported audio. */
    val channels: Int? = null,
    /** Decoded audio sample rate in hertz. Null for subtitles and unreported audio. */
    val sampleRateHz: Int? = null,
    /**
     * True for a track added from a separate file (`sub-add`) rather than one
     * the media itself carries. Such a track is labelled with the title it was
     * added under, which is how an addon subtitle is told apart from the
     * file's own.
     */
    val external: Boolean = false,
)

data class PlayerTracks(
    val audio: List<PlayerTrack> = emptyList(),
    val subtitles: List<PlayerTrack> = emptyList(),
    val selectedAudioId: String? = null,
    val selectedSubtitleId: String? = null,
)

/**
 * What the engine is doing while it refills its cache, reported only while
 * playback is actually stalled on it.
 *
 * Every figure is separately optional because a host can know it is stalled
 * without knowing how fast it is recovering, and a zero would say something
 * different and wrong: "stalled, downloading nothing".
 */
data class PlayerBuffering(
    /** How full the cache is against the engine's own refill goal, 0..100. */
    val percent: Int? = null,
    val bytesPerSecond: Long? = null,
    /** Media the cache holds ahead of the playhead. */
    val cachedSeconds: Double? = null,
)

/**
 * How captions are drawn, as one value because the four settings are stored,
 * restored and applied together: applying them one at a time on load would
 * repaint the caption in three intermediate looks first.
 */
data class SubtitleStyle(
    val scale: Double = 1.0,
    val font: String? = null,
    val outlineWidthPixels: Double = DefaultOutlineWidthPixels,
    val shadowOffsetPixels: Double = 0.0,
    /** The text colour as `#RRGGBB`. */
    val colorHex: String = DefaultColorHex,
    /** A dark box behind the whole line, in place of outline and shadow. */
    val background: Boolean = false,
    /** How far the line rests above its usual place, in percent of the picture's height. */
    val raisePercent: Int = 0,
) {
    companion object {
        /** The renderer's own outline weight, which is what "normal" means. */
        const val DefaultOutlineWidthPixels = 3.0
        const val DefaultColorHex = "#FFFFFF"

        /** The box behind the line when [background] is on: black at 70%, as `#AARRGGBB`. */
        const val BackgroundBoxHex = "#B3000000"
    }
}

/**
 * The decoded picture as the engine reports it: display size, transfer
 * (`pq`, `hlg`, `bt.1886`…) and whether the stream is Dolby Vision. Zero sizes
 * mean no picture yet. What the player's quality medal is classified from, so
 * it describes the file that is actually playing, not what its name claims.
 */
data class VideoFormat(
    val width: Int = 0,
    val height: Int = 0,
    val gamma: String? = null,
    val dolbyVision: Boolean = false,
    /** Frames per second as the file states it, or as decoding measures it; null before either is known. */
    val frameRate: Double? = null,
    /**
     * The Dolby Vision profile the video track states, null for none or not
     * stated. Only hosts that read it report it; it decides nothing on its own.
     */
    val dolbyVisionProfile: Int? = null,
    /**
     * For a [dolbyVisionProfile] whose picture is wrong without Dolby Vision
     * processing: whether the engine was seen to apply it to the frames it
     * draws. Null until judged, and for every other picture.
     */
    val dolbyVisionProcessed: Boolean? = null,
)

sealed interface PlayerEvent {
    data class Ready(val durationSeconds: Double?) : PlayerEvent
    data class PositionChanged(val positionSeconds: Double) : PlayerEvent
    data class PauseChanged(val paused: Boolean) : PlayerEvent
    data class TracksChanged(val tracks: PlayerTracks) : PlayerEvent

    /**
     * The cache started or stopped stalling playback. The figures are only
     * meaningful while [active]; when it clears they are absent rather than
     * frozen at their last values, so nothing can display a stale rate.
     */
    data class BufferingChanged(
        val active: Boolean,
        val percent: Int? = null,
        val bytesPerSecond: Long? = null,
        val cachedSeconds: Double? = null,
    ) : PlayerEvent

    /**
     * How far into the media the cache now reaches, in seconds from the start,
     * which is what the transport bar draws its buffered fill from. Separate
     * from [BufferingChanged] because it moves the whole time a stream plays,
     * not only while it stalls.
     */
    data class BufferedPositionChanged(val positionSeconds: Double) : PlayerEvent

    data class VideoFormatChanged(val format: VideoFormat) : PlayerEvent

    /** The file's chapters as the engine lists them, uncleaned; see [usableChapters]. */
    data class ChaptersChanged(val chapters: List<PlayerChapter>) : PlayerEvent

    data object NaturalEnd : PlayerEvent
    /**
     * The engine is no longer at the end: the viewer sought back from it. The
     * file stays loaded and paused there, so playback carries on from here.
     */
    data object EndCleared : PlayerEvent

    /**
     * The engine finished a seek: the next position it reports is where the
     * seek went. Only hosts that say [PlayerPort.reportsSeekSettled] send it.
     */
    data object SeekSettled : PlayerEvent
    data class Error(val message: String, val failure: PlaybackFailure = PlaybackFailure.Source) : PlayerEvent
    data object Teardown : PlayerEvent
}

/** What kind of failure ended playback, for a screen that says more than the engine's message. */
enum class PlaybackFailure {
    /** The source could not be opened or played; the engine's message says why. */
    Source,

    /**
     * The file opened, but its picture is in a format this device cannot play
     * at a usable speed. Retrying the same file cannot help. Only the TV's
     * core reports it; other hosts never do.
     */
    UnsupportedVideo,
}

interface PlayerPort {
    suspend fun load(item: MediaItem)

    /**
     * True when [load] with a start position opens the file there, so the
     * session need not seek once it is open. False keeps the session's own
     * seek after opening, which is how every host worked before this existed.
     */
    val opensAtStartPosition: Boolean get() = false

    /**
     * True when the file being loaded takes [seekTo] before it is open, so
     * its start can still be moved unseen. Read after [load]: it may depend
     * on the file.
     */
    val seeksBeforeOpen: Boolean get() = false

    /**
     * Loads [item] to start at [startPositionSeconds], or at its beginning
     * when null. Only called where [opensAtStartPosition]; otherwise a plain
     * [load].
     */
    suspend fun load(item: MediaItem, startPositionSeconds: Double?) = load(item)

    /**
     * The audio languages to prefer when a file loads, most wanted first, as
     * every spelling a file might tag them with. Empty leaves the choice to
     * the file's own default track. Set before [load]; it holds for every
     * file after it.
     *
     * A no-op where the host does not take it yet: the file's default track
     * plays, as it did before this existed.
     */
    suspend fun setPreferredAudioLanguages(codes: List<String>) = Unit
    suspend fun setPaused(paused: Boolean)
    suspend fun seekTo(positionSeconds: Double)

    /**
     * True when the host sends [PlayerEvent.SeekSettled] after each seek, so
     * a seek's point is held until it has landed. False lets the point go at
     * the first position after the seek was handed over, for a host whose
     * engine already reports the point it is seeking to.
     */
    val reportsSeekSettled: Boolean get() = false

    /**
     * A quick seek for remote presses: to the nearest keyframe at or past
     * [positionSeconds] in the direction of travel ([forward]), so a press
     * never lands short of where it was or behind it. A host without one
     * seeks exactly, as [seekTo].
     */
    suspend fun seekNearKeyframe(positionSeconds: Double, forward: Boolean) = seekTo(positionSeconds)
    suspend fun selectAudioTrack(id: String?)
    suspend fun selectSubtitleTrack(id: String?)

    /** Applies to the running core; one second of media takes `1 / rate` seconds. */
    suspend fun setPlaybackRate(rate: Double)

    /** Shifts the sound against the picture. Positive plays the sound later. */
    suspend fun setAudioDelay(seconds: Double)

    /**
     * Whether the picture fills the screen and loses its edges, or fits inside
     * it and leaves bars. Everything between the two is a compromise nobody
     * asked for, which is why this is a choice of two rather than a zoom.
     */
    suspend fun setVideoFillsScreen(fills: Boolean)

    // Live subtitle controls: these must apply to the running core without
    // recreating it — the exact capability libVLC lacked on mobile.
    suspend fun setSubtitleDelay(seconds: Double)
    suspend fun setSubtitleScale(scale: Double)
    suspend fun setSubtitleFont(font: String?)

    /**
     * Whether a styled script keeps its own fonts and positions, or is
     * overridden with the app's styling. Only script formats (ASS/SSA) carry
     * styling to keep; for everything else this is inert by construction.
     */
    suspend fun setSubtitleTrackStyling(keepScript: Boolean)

    /**
     * Outline and drop shadow, in the same pixel units the renderer draws them
     * in. Named in pixels rather than as a preset because the engine has no
     * opinion about what "thick" means; the screen owns that mapping.
     */
    suspend fun setSubtitleOutline(widthPixels: Double)
    suspend fun setSubtitleShadow(offsetPixels: Double)

    /**
     * The text's colour ([colorHex], `#RRGGBB`) and whether a dark box sits
     * behind the whole line ([background]), as the desktop draws it.
     */
    suspend fun setSubtitleLook(colorHex: String, background: Boolean)

    /**
     * Lifts the caption off the bottom edge by [percent] of the video height,
     * so the chrome's bottom bar does not land on top of it. Zero is the
     * renderer's own resting place.
     */
    suspend fun setSubtitleLift(percent: Int)

    /**
     * Adds a subtitle file and selects it. [title] names the track in the
     * engine's list (without it mpv falls back to the file name, which for a
     * cached addon subtitle is a digest), and [lang] is its language code.
     * Either may be null; [lang] is only meaningful with a [title].
     */
    suspend fun addSubtitle(url: String, title: String? = null, lang: String? = null)

    /**
     * Tears the video decode chain down and returns once it is gone, so the
     * render surface can be taken away without the core still using it.
     *
     * This has to be awaited before the surface disappears, never afterwards.
     * A hardware decoder mid-frame cannot answer a request to give up its
     * surface, and the surface's owner is waiting on the main thread for
     * exactly that answer — which is a deadlock, not a slow frame. The next
     * [load] restores video.
     *
     * Platforms whose surface outlives the screens that show it have nothing
     * to release, and say so by leaving this alone.
     */
    suspend fun releaseVideoOutput() = Unit

    suspend fun teardown()
}
