package com.lastprojects.halo.player

enum class PlaybackStatus {
    Idle,
    Loading,
    Playing,
    Paused,
    Ended,
    Failed,
    Released,
}

data class PlayerState(
    val current: MediaItem? = null,
    val status: PlaybackStatus = PlaybackStatus.Idle,
    val positionSeconds: Double = 0.0,
    val durationSeconds: Double? = null,
    /**
     * True once the engine has opened [current]'s file, which is when it
     * accepts an added subtitle and when the track list it reports next is
     * this file's own. Separate from [durationSeconds] because a stream of
     * unknown length opens without one. Cleared by every new load; a load that
     * fails before opening leaves it false.
     */
    val opened: Boolean = false,
    val tracks: PlayerTracks = PlayerTracks(),
    /** Non-null only while the cache is stalling playback. */
    val buffering: PlayerBuffering? = null,
    /** How far into the media the cache reaches, or null before the engine says. */
    val bufferedPositionSeconds: Double? = null,
    /** The decoded picture; empty until the engine has one. */
    val videoFormat: VideoFormat = VideoFormat(),
    /** The file's chapters as the engine reported them, before [usableChapters]. */
    val chapters: List<PlayerChapter> = emptyList(),
    val error: String? = null,
    /** Set with [error]: which kind of failure it is. */
    val failure: PlaybackFailure? = null,
    // Local echoes of the last requested live controls. The core is the source
    // of truth; these exist so the shell can display what it asked for without
    // waiting for a property observation that some platform hosts cannot emit.
    val playbackRate: Double = 1.0,
    /** True when the picture is cropped to fill the screen rather than fitted inside it. */
    val videoFillsScreen: Boolean = false,
    val audioDelaySeconds: Double = 0.0,
    val subtitleDelaySeconds: Double = 0.0,
    val subtitleScale: Double = 1.0,
    val subtitleFont: String? = null,
    /** True while a styled script keeps its own fonts and positions. */
    val subtitleTrackStyling: Boolean = true,
    /**
     * Where the last seek is going, until it has landed: a seek on a stream
     * can take seconds, and the engine reports the old place meanwhile.
     */
    val seekTargetSeconds: Double? = null,
) {
    /**
     * Where playback is headed: a pending seek's point, else [positionSeconds].
     * What a further skip counts from and what is saved as the viewer's place,
     * so two quick skips add up and leaving right after one keeps its point.
     */
    val intendedPositionSeconds: Double get() = seekTargetSeconds ?: positionSeconds
}

class PlayerPresenter(
    private val player: PlayerPort,
) {
    var state: PlayerState = PlayerState()
        private set

    // How far the pending seek ([PlayerState.seekTargetSeconds]) has got: the
    // engine has it ([seekHandedOver]), or it has said it landed
    // ([seekLanded]); either way the next position lets the point go.
    // [seekGeneration] keeps an older seek's return from speaking for a newer one.
    private var seekGeneration = 0L
    private var seekHandedOver = false
    private var seekLanded = false

    /**
     * [onLoading] runs once the new item's Loading state is set and before the
     * load is awaited. Loading can take a while (a host may suspend every core
     * call), and until a caller republishes, observers would keep seeing the
     * previous item's state and act on it on the new item's behalf.
     */
    /** Whether [start] can open a file at a place ([PlayerPort.opensAtStartPosition]). */
    val opensAtStartPosition: Boolean get() = player.opensAtStartPosition

    /** Whether the file loading can still be moved before it opens ([PlayerPort.seeksBeforeOpen]). */
    val seeksBeforeOpen: Boolean get() = player.seeksBeforeOpen

    suspend fun start(item: MediaItem, startPositionSeconds: Double? = null, onLoading: () -> Unit = {}) {
        if (state.status == PlaybackStatus.Released) return
        forgetSeek()
        state = freshState(item, PlaybackStatus.Loading)
        onLoading()
        if (startPositionSeconds != null && player.opensAtStartPosition) {
            player.load(item, startPositionSeconds)
        } else {
            player.load(item)
        }
    }

    /** The item being loaded will not be played: nothing is loading, and nothing of its file is kept. */
    fun dropLoad() {
        val item = state.current ?: return
        if (state.status == PlaybackStatus.Released) return
        forgetSeek()
        state = freshState(item, PlaybackStatus.Idle)
    }

    private fun freshState(item: MediaItem, status: PlaybackStatus) = PlayerState(
        current = item,
        status = status,
        // These are core properties, not file properties. libmpv retains
        // them across loadfile, so the UI echoes must retain them too.
        playbackRate = state.playbackRate,
        videoFillsScreen = state.videoFillsScreen,
        audioDelaySeconds = state.audioDelaySeconds,
        subtitleDelaySeconds = state.subtitleDelaySeconds,
        subtitleScale = state.subtitleScale,
        subtitleFont = state.subtitleFont,
        subtitleTrackStyling = state.subtitleTrackStyling,
    )

    suspend fun setPaused(paused: Boolean) {
        if (state.status == PlaybackStatus.Released) return
        player.setPaused(paused)
    }

    /**
     * [onTargetSet] runs once the seek's point is in [state] and before the
     * engine is awaited, so a second skip right after this one counts from it.
     */
    suspend fun seekTo(positionSeconds: Double, onTargetSet: () -> Unit = {}) {
        if (state.status == PlaybackStatus.Released || !positionSeconds.isFinite()) return
        val target = holdSeekTarget(positionSeconds)
        onTargetSet()
        val generation = seekGeneration
        player.seekTo(target)
        seekHandedOverIfCurrent(generation)
    }

    suspend fun seekNearKeyframe(positionSeconds: Double, forward: Boolean, onTargetSet: () -> Unit = {}) {
        if (state.status == PlaybackStatus.Released || !positionSeconds.isFinite()) return
        val target = holdSeekTarget(positionSeconds)
        onTargetSet()
        val generation = seekGeneration
        player.seekNearKeyframe(target, forward)
        seekHandedOverIfCurrent(generation)
    }

    /** Keeps [positionSeconds], within the file, as the point playback is headed for. */
    private fun holdSeekTarget(positionSeconds: Double): Double {
        val end = state.durationSeconds?.takeIf { it > 0.0 }
        val target = positionSeconds.coerceAtLeast(0.0).let { if (end != null) it.coerceAtMost(end) else it }
        seekGeneration += 1
        seekHandedOver = false
        seekLanded = false
        state = state.copy(seekTargetSeconds = target)
        return target
    }

    private fun seekHandedOverIfCurrent(generation: Long) {
        if (generation == seekGeneration && state.seekTargetSeconds != null) seekHandedOver = true
    }

    private fun forgetSeek() {
        seekGeneration += 1
        seekHandedOver = false
        seekLanded = false
    }

    suspend fun selectAudioTrack(id: String?) {
        if (state.status == PlaybackStatus.Released) return
        player.selectAudioTrack(id)
    }

    suspend fun selectSubtitleTrack(id: String?) {
        if (state.status == PlaybackStatus.Released) return
        player.selectSubtitleTrack(id)
    }

    suspend fun setPlaybackRate(rate: Double) {
        if (state.status == PlaybackStatus.Released || !rate.isFinite() || rate <= 0.0) return
        player.setPlaybackRate(rate)
        state = state.copy(playbackRate = rate)
    }

    suspend fun setVideoFillsScreen(fills: Boolean) {
        if (state.status == PlaybackStatus.Released) return
        player.setVideoFillsScreen(fills)
        state = state.copy(videoFillsScreen = fills)
    }

    suspend fun setAudioDelay(seconds: Double) {
        if (state.status == PlaybackStatus.Released || !seconds.isFinite()) return
        player.setAudioDelay(seconds)
        state = state.copy(audioDelaySeconds = seconds)
    }

    suspend fun setSubtitleDelay(seconds: Double) {
        if (state.status == PlaybackStatus.Released || !seconds.isFinite()) return
        player.setSubtitleDelay(seconds)
        state = state.copy(subtitleDelaySeconds = seconds)
    }

    suspend fun setSubtitleScale(scale: Double) {
        if (state.status == PlaybackStatus.Released || !scale.isFinite() || scale <= 0.0) return
        player.setSubtitleScale(scale)
        state = state.copy(subtitleScale = scale)
    }

    suspend fun setSubtitleFont(font: String?) {
        if (state.status == PlaybackStatus.Released) return
        player.setSubtitleFont(font)
        state = state.copy(subtitleFont = font)
    }

    suspend fun setSubtitleTrackStyling(keepScript: Boolean) {
        if (state.status == PlaybackStatus.Released) return
        player.setSubtitleTrackStyling(keepScript)
        state = state.copy(subtitleTrackStyling = keepScript)
    }

    /**
     * Outline and shadow have no echo in [PlayerState]: nothing on screen shows
     * them back, and a field no reader consults is a second source of truth
     * waiting to disagree with the engine.
     */
    suspend fun setSubtitleOutline(widthPixels: Double) {
        if (state.status == PlaybackStatus.Released || !widthPixels.isFinite() || widthPixels < 0.0) return
        player.setSubtitleOutline(widthPixels)
    }

    suspend fun setPreferredAudioLanguages(codes: List<String>) {
        if (state.status == PlaybackStatus.Released) return
        player.setPreferredAudioLanguages(codes)
    }

    suspend fun setSubtitleShadow(offsetPixels: Double) {
        if (state.status == PlaybackStatus.Released || !offsetPixels.isFinite() || offsetPixels < 0.0) return
        player.setSubtitleShadow(offsetPixels)
    }

    suspend fun setSubtitleLook(colorHex: String, background: Boolean) {
        if (state.status == PlaybackStatus.Released || !SubtitleColorHexPattern.matches(colorHex)) return
        player.setSubtitleLook(colorHex, background)
    }

    suspend fun setSubtitleLift(percent: Int) {
        if (state.status == PlaybackStatus.Released) return
        player.setSubtitleLift(percent.coerceIn(0, MaxSubtitleLiftPercent))
    }

    suspend fun addSubtitle(url: String, title: String? = null, lang: String? = null) {
        if (state.status == PlaybackStatus.Released || url.isBlank()) return
        player.addSubtitle(url, title, lang)
    }

    suspend fun onEvent(event: PlayerEvent) {
        // A real core emits initial property observations (pause, empty
        // track-list) at creation, before any load. Playback events without a
        // requested media item must not move the presenter out of Idle —
        // otherwise ensurePlayerStarted() sees non-Idle and never loads.
        if (state.status == PlaybackStatus.Idle && event !is PlayerEvent.TracksChanged) return

        // Ended gives way only to the engine leaving the end, which is a seek
        // back the viewer made. Everything else it drops: a file reports its
        // last position and pause on the way out, and reading those as
        // playback would hide the end the screen is about to act on. Failure
        // and release stay final, so a late end can never trigger autoplay.
        if (state.status == PlaybackStatus.Ended && event == PlayerEvent.EndCleared) {
            state = state.copy(status = PlaybackStatus.Paused)
            return
        }
        val isTerminal = when (state.status) {
            PlaybackStatus.Ended,
            PlaybackStatus.Failed,
            PlaybackStatus.Released -> true
            else -> false
        }
        if (isTerminal && event != PlayerEvent.Teardown) return

        state = when (event) {
            is PlayerEvent.Ready -> state.copy(
                status = PlaybackStatus.Playing,
                opened = true,
                durationSeconds = event.durationSeconds?.takeIf { it.isFinite() && it >= 0.0 },
                error = null,
                failure = null,
            )
            is PlayerEvent.PositionChanged -> {
                // The first position after the seek landed is where it went.
                val landed = state.seekTargetSeconds != null &&
                    (seekLanded || (!player.reportsSeekSettled && seekHandedOver))
                if (landed) forgetSeek()
                state.copy(
                    positionSeconds = event.positionSeconds.takeIf { it.isFinite() }?.coerceAtLeast(0.0)
                        ?: state.positionSeconds,
                    seekTargetSeconds = if (landed) null else state.seekTargetSeconds,
                )
            }
            // An earlier seek's landing can arrive after a newer seek was
            // asked for; it then lets the newer point go a little early,
            // which is no worse than not holding it at all.
            PlayerEvent.SeekSettled -> {
                if (state.seekTargetSeconds != null) seekLanded = true
                state
            }
            is PlayerEvent.PauseChanged -> state.copy(
                status = if (event.paused) PlaybackStatus.Paused else PlaybackStatus.Playing,
            )
            is PlayerEvent.TracksChanged -> state.copy(tracks = event.tracks)
            is PlayerEvent.BufferingChanged -> state.copy(buffering = event.toBuffering())
            is PlayerEvent.BufferedPositionChanged -> state.copy(
                bufferedPositionSeconds = event.positionSeconds
                    .takeIf { it.isFinite() && it >= 0.0 }
                    ?: state.bufferedPositionSeconds,
            )
            is PlayerEvent.VideoFormatChanged -> state.copy(videoFormat = event.format)
            is PlayerEvent.ChaptersChanged -> state.copy(chapters = event.chapters)
            PlayerEvent.NaturalEnd -> state.copy(status = PlaybackStatus.Ended, buffering = null)
            // Only meaningful at the end, which is handled above.
            PlayerEvent.EndCleared -> state
            // Nothing is being filled once playback has failed, and a stall is
            // a common way to arrive here, so the overlay must not survive
            // underneath the error card.
            is PlayerEvent.Error -> state.copy(
                status = PlaybackStatus.Failed,
                error = event.message,
                failure = event.failure,
                buffering = null,
            )
            PlayerEvent.Teardown -> state.copy(status = PlaybackStatus.Released)
        }
    }

    suspend fun close() {
        if (state.status == PlaybackStatus.Released) return
        try {
            player.teardown()
        } finally {
            onEvent(PlayerEvent.Teardown)
        }
    }
}

/**
 * Half the picture is as far as a caption can sensibly be pushed; past that it
 * is no longer a caption, and a bad persisted value must not be able to send it
 * off the top of the frame.
 */
private const val MaxSubtitleLiftPercent = 50
private val SubtitleColorHexPattern = Regex("^#[0-9A-Fa-f]{6}$")

/**
 * Drops the figures a host reported as unusable, so the state never carries a
 * negative rate or a non-finite cache depth into a formatter.
 */
private fun PlayerEvent.BufferingChanged.toBuffering(): PlayerBuffering? {
    if (!active) return null
    return PlayerBuffering(
        percent = percent?.coerceIn(0, 100),
        bytesPerSecond = bytesPerSecond?.takeIf { it >= 0L },
        cachedSeconds = cachedSeconds?.takeIf { it.isFinite() && it >= 0.0 },
    )
}
