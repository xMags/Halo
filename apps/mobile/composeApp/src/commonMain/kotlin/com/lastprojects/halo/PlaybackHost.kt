package com.lastprojects.halo

import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withTimeoutOrNull
import com.lastprojects.halo.player.MediaItem
import com.lastprojects.halo.player.PlaybackStatus
import com.lastprojects.halo.player.PlayerEvent
import com.lastprojects.halo.player.PlayerPort
import com.lastprojects.halo.player.PlayerPresenter
import com.lastprojects.halo.player.PlayerState
import com.lastprojects.halo.player.SubtitleStyle

/**
 * The app's single playback owner: one presenter over the one native core the
 * platform host holds.
 *
 * There is exactly one because there is exactly one core — a second presenter
 * would issue commands to the same engine while believing it owned it. It
 * therefore outlives every screen, which is also why native events can be
 * collected for the app's whole lifetime rather than only while a player is on
 * screen.
 *
 * [state] exists because [PlayerPresenter] holds a plain mutable field: it is
 * driven from callbacks off the main thread and predates Compose entirely, so
 * this republishes it as something a screen can collect.
 */
internal class PlaybackHost(private val playerPort: PlayerPort) {
    val playerPresenter = PlayerPresenter(playerPort)

    private val _state = MutableStateFlow(playerPresenter.state)
    val state: StateFlow<PlayerState> = _state.asStateFlow()

    private val startMutex = Mutex()

    /** Republishes what the presenter now holds, after a caller has driven it. */
    fun publish() {
        _state.value = playerPresenter.state
    }

    /**
     * A file opened by [playHeld] whose start is not decided yet. The engine
     * has it, paused; what the engine says of it is kept here and shown to
     * nobody, so no screen, progress report or watchdog acts on a file that
     * may turn out not to be the title. Main thread only, like the events.
     */
    internal class HeldStart internal constructor() {
        internal val events = mutableListOf<PlayerEvent>()

        /** What the viewer asked for meanwhile; applied when the file starts. */
        internal var paused = false

        /** Decided against, or left: the file never starts, and nothing it says counts. */
        internal var dropped = false
    }

    private var held: HeldStart? = null

    private val _heldFrameRate = MutableStateFlow<Double?>(null)

    /**
     * The frame rate of the file being held, which [state] does not show yet.
     * A display that has to change its mode for the file needs seconds for
     * it, so it is told while the file waits and not once it starts.
     */
    val heldFrameRate: StateFlow<Double?> = _heldFrameRate.asStateFlow()

    /** How often the file loaded last was moved, by the viewer or for them; a held file is not moved. */
    var seeksSinceLoad = 0
        private set

    suspend fun onEvent(event: PlayerEvent) {
        val hold = held
        if (hold != null && event != PlayerEvent.Teardown) {
            // The pause of the hold itself is nobody's choice.
            if (!hold.dropped && event !is PlayerEvent.PauseChanged) hold.events += event
            if (!hold.dropped && event is PlayerEvent.VideoFormatChanged) _heldFrameRate.value = event.format.frameRate
            return
        }
        playerPresenter.onEvent(event)
        publish()
    }

    /**
     * Starts [item], replacing whatever was playing.
     *
     * Deliberately not a teardown-then-load: `teardown` is terminal on the
     * presenter and, on iOS, terminal on the core as well, so a player screen
     * that tore down on the way out would work exactly once per launch.
     */
    /** Whether [play] can open a file where it was left, with no seek after it opens. */
    val opensAtStartPosition: Boolean get() = playerPresenter.opensAtStartPosition

    /** Whether [seekTo] moves the file loading before it opens, so nobody sees the move. */
    val seeksBeforeOpen: Boolean get() = playerPresenter.seeksBeforeOpen

    suspend fun play(item: MediaItem, startPositionSeconds: Double? = null) {
        held = null
        _heldFrameRate.value = null
        seeksSinceLoad = 0
        // Published before the load is awaited, so a screen for the new item
        // never reads the previous one's position, tracks or end as its own.
        playerPresenter.start(item, onLoading = ::publish, startPositionSeconds = startPositionSeconds)
        // `pause` belongs to the core, not to the file: whatever paused the
        // previous source is still in force when the next one loads, and the
        // iOS core additionally loads paused on purpose so automation is not
        // racing wall-clock playback. Choosing something to watch says watch
        // it, on both platforms, rather than trusting a load to arrive
        // unpaused.
        playerPresenter.setPaused(false)
        publish()
    }

    /**
     * Opens [item] as [play] does, but paused and with the player still
     * loading for everyone else, until [startHeld] or [dropHeld] decides. For
     * a check that can run while the file opens instead of before it.
     */
    suspend fun playHeld(item: MediaItem, startPositionSeconds: Double? = null): HeldStart {
        val hold = HeldStart()
        held = hold
        _heldFrameRate.value = null
        seeksSinceLoad = 0
        playerPresenter.setPaused(true)
        playerPresenter.start(item, onLoading = ::publish, startPositionSeconds = startPositionSeconds)
        // Again after the load: another engine may have taken the file, whose pause is its own.
        if (held === hold) playerPresenter.setPaused(true)
        return hold
    }

    /** Lets [hold]'s file start; nothing when another file or an exit came first. */
    suspend fun startHeld(hold: HeldStart) {
        if (held !== hold || hold.dropped) return
        held = null
        hold.events.forEach { playerPresenter.onEvent(it) }
        // Already paused, so the engine reports no change for this.
        if (hold.paused) playerPresenter.onEvent(PlayerEvent.PauseChanged(true))
        publish()
        _heldFrameRate.value = null
        if (!hold.paused) playerPresenter.setPaused(false)
        publish()
    }

    /** [hold]'s file is not the title: it stays paused and unseen until the next [play]. */
    fun dropHeld(hold: HeldStart) {
        if (held !== hold || hold.dropped) return
        discard(hold)
        playerPresenter.dropLoad()
        publish()
    }

    private fun discard(hold: HeldStart) {
        hold.dropped = true
        hold.events.clear()
        _heldFrameRate.value = null
    }

    /**
     * Stops the picture and the sound without ending the session, which is what
     * leaving a player screen means as long as [play] is the only way back in.
     */
    suspend fun pause() = setPaused(true)

    /**
     * Transport controls, here rather than on the presenter directly, so that a
     * screen never reaches past the owner to the engine: the presenter's state
     * has to be republished after every command, and a caller that drove it
     * itself would have to remember to.
     */
    suspend fun setPaused(paused: Boolean) {
        held?.let {
            it.paused = paused
            return
        }
        playerPresenter.setPaused(paused)
        publish()
    }

    /**
     * Nothing while a file is held: its place is not shown yet, so a skip
     * would count from the start and lose where the video was left.
     */
    suspend fun seekTo(positionSeconds: Double) {
        if (held != null) return
        seeksSinceLoad++
        playerPresenter.seekTo(positionSeconds, onTargetSet = ::publish)
        publish()
    }

    /**
     * A skip of [seconds] from where playback is headed, read when the skip
     * runs: presses quicker than the screen redraws each count from the
     * point the one before set, so they add up instead of repeating.
     */
    suspend fun skipBy(seconds: Double) {
        seekTo(state.value.intendedPositionSeconds + seconds)
    }

    /** A remote press's seek: the nearest keyframe that way; see [PlayerPort.seekNearKeyframe]. */
    suspend fun seekNearKeyframe(positionSeconds: Double, forward: Boolean) {
        if (held != null) return
        seeksSinceLoad++
        playerPresenter.seekNearKeyframe(positionSeconds, forward, onTargetSet = ::publish)
        publish()
    }

    /**
     * Track selection and subtitle styling. All of these apply to the running
     * core without reloading it, which is what makes tuning them while watching
     * possible at all.
     */
    suspend fun selectAudioTrack(id: String?) {
        playerPresenter.selectAudioTrack(id)
        publish()
    }

    suspend fun selectSubtitleTrack(id: String?) {
        playerPresenter.selectSubtitleTrack(id)
        publish()
    }

    suspend fun setPlaybackRate(rate: Double) {
        playerPresenter.setPlaybackRate(rate)
        publish()
    }

    suspend fun setVideoFillsScreen(fills: Boolean) {
        playerPresenter.setVideoFillsScreen(fills)
        publish()
    }

    suspend fun setAudioDelay(seconds: Double) {
        playerPresenter.setAudioDelay(seconds)
        publish()
    }

    suspend fun setSubtitleScale(scale: Double) {
        playerPresenter.setSubtitleScale(scale)
        publish()
    }

    suspend fun setSubtitleDelay(seconds: Double) {
        playerPresenter.setSubtitleDelay(seconds)
        publish()
    }

    suspend fun setSubtitleFont(font: String?) {
        playerPresenter.setSubtitleFont(font)
        publish()
    }

    /**
     * The stored caption appearance, applied as one step. Callers restore this
     * before starting a source so the first caption is already right, rather
     * than correcting itself a moment after it appears.
     */
    suspend fun applySubtitleStyle(style: SubtitleStyle) {
        playerPresenter.setSubtitleScale(style.scale)
        playerPresenter.setSubtitleFont(style.font)
        playerPresenter.setSubtitleOutline(style.outlineWidthPixels)
        playerPresenter.setSubtitleShadow(style.shadowOffsetPixels)
        playerPresenter.setSubtitleLook(style.colorHex, style.background)
        // The engine starts at mpv's own `yes`, which is neither of the
        // switch's two states, so the switch's state is applied as well.
        playerPresenter.setSubtitleTrackStyling(playerPresenter.state.subtitleTrackStyling)
        publish()
    }

    suspend fun setSubtitleTrackStyling(keepScript: Boolean) {
        playerPresenter.setSubtitleTrackStyling(keepScript)
        publish()
    }

    suspend fun setSubtitleOutline(widthPixels: Double) {
        playerPresenter.setSubtitleOutline(widthPixels)
        publish()
    }

    suspend fun setSubtitleShadow(offsetPixels: Double) {
        playerPresenter.setSubtitleShadow(offsetPixels)
        publish()
    }

    suspend fun setSubtitleLook(colorHex: String, background: Boolean) {
        playerPresenter.setSubtitleLook(colorHex, background)
        publish()
    }

    /** The audio languages the engine prefers when the next file loads; see [PlayerPort.setPreferredAudioLanguages]. */
    suspend fun setPreferredAudioLanguages(codes: List<String>) {
        playerPresenter.setPreferredAudioLanguages(codes)
    }

    suspend fun setSubtitleLift(percent: Int) {
        playerPresenter.setSubtitleLift(percent)
        publish()
    }

    suspend fun addSubtitle(url: String, title: String? = null, lang: String? = null) {
        playerPresenter.addSubtitle(url, title, lang)
        publish()
    }

    /**
     * Winds playback down far enough that the screen showing it can be taken
     * apart: sound stops, and the video decoder is destroyed and confirmed gone.
     *
     * This must be awaited *before* the player screen leaves, not as it leaves.
     * The render surface dies with that screen, and a decoder still holding
     * buffers cannot answer the surface owner's request to release it — the two
     * wait on each other on the main thread, which the system reports as the app
     * having stopped responding.
     */
    suspend fun windDownForExit() {
        held?.let(::discard)
        // Pausing is a courtesy on the way out; the release below is what the
        // exit needs, and it has its own bound. An engine that never answers
        // the pause (its command queue stuck) must not keep the viewer in the
        // player with Back doing nothing.
        withTimeoutOrNull(ExitPauseTimeoutMillis) { playerPresenter.setPaused(true) }
        playerPort.releaseVideoOutput()
        publish()
    }

    /**
     * Loads only if nothing is playing yet — the diagnostics harness re-enters
     * its screen repeatedly and must not restart the core each time.
     */
    suspend fun ensurePlayerStarted(current: MediaItem) {
        startMutex.withLock {
            if (playerPresenter.state.status != PlaybackStatus.Idle) return
            playerPresenter.start(current)
            publish()
        }
    }
}

/** Long enough for a healthy engine to pause, short enough not to feel like a hang. */
private const val ExitPauseTimeoutMillis = 2_000L
