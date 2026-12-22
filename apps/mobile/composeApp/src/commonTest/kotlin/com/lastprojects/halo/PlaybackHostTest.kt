package com.lastprojects.halo

import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.awaitCancellation
import kotlinx.coroutines.launch
import kotlinx.coroutines.test.runTest
import com.lastprojects.halo.player.MediaItem
import com.lastprojects.halo.player.PlaybackStatus
import com.lastprojects.halo.player.PlayerEvent
import com.lastprojects.halo.player.PlayerPort
import com.lastprojects.halo.player.SubtitleStyle
import com.lastprojects.halo.player.VideoFormat
import kotlin.test.Test
import kotlin.test.assertEquals

class PlaybackHostTest {
    private val current = MediaItem("one", "Episode one", "https://example.test/one.mp4")
    private val next = MediaItem("two", "Episode two", "https://example.test/two.mp4")

    @Test
    fun quickSkipsAddUpWhileTheEngineIsStillSeeking() = runTest {
        val port = RecordingPlayerPort()
        val host = PlaybackHost(port)
        host.play(current)
        host.onEvent(PlayerEvent.Ready(durationSeconds = 60.0))
        host.onEvent(PlayerEvent.PositionChanged(45.0))
        // The engine holds every seek, as one on a slow stream does.
        port.seekGate = CompletableDeferred()

        val first = launch { host.skipBy(-10.0) }
        val second = launch { host.skipBy(-10.0) }
        testScheduler.runCurrent()

        assertEquals(listOf(35.0, 25.0), port.seeks)
        assertEquals(25.0, host.state.value.intendedPositionSeconds)
        port.seekGate?.complete(Unit)
        first.join()
        second.join()
    }

    @Test
    fun aFileMovedBeforeItOpensStartsThereWithNothingLeftToLand() = runTest {
        val port = RecordingPlayerPort()
        val host = PlaybackHost(port)
        host.play(current)

        host.seekTo(30.0)
        assertEquals(listOf(30.0), port.seeks)
        assertEquals(PlaybackStatus.Loading, host.state.value.status)

        host.onEvent(PlayerEvent.SeekSettled)
        host.onEvent(PlayerEvent.PositionChanged(30.0))
        host.onEvent(PlayerEvent.Ready(durationSeconds = 60.0))
        assertEquals(PlaybackStatus.Playing, host.state.value.status)
        assertEquals(30.0, host.state.value.positionSeconds)
        assertEquals(null, host.state.value.seekTargetSeconds)
    }

    @Test
    fun repeatedScreenEntryDoesNotReloadOrReplaceThePlayerCore() = runTest {
        val port = RecordingPlayerPort()
        val host = PlaybackHost(port)

        host.ensurePlayerStarted(current)
        host.ensurePlayerStarted(current)

        assertEquals(listOf(current), port.loads)
        assertEquals(current, host.playerPresenter.state.current)
    }

    @Test
    fun playingASecondSourceReloadsWithoutTearingTheCoreDown() = runTest {
        val port = RecordingPlayerPort()
        val host = PlaybackHost(port)

        host.play(current)
        host.play(next)

        // Teardown is terminal — on the presenter, and on the iOS core, which
        // shuts libmpv down for good. Leaving a player screen must therefore
        // never reach for it, or the next source of the session plays nothing.
        assertEquals(listOf(current, next), port.loads)
        assertEquals(0, port.teardownCount)
        assertEquals(next, host.state.value.current)
    }

    @Test
    fun playingUnpausesWhatALeavingScreenPaused() = runTest {
        val port = RecordingPlayerPort()
        val host = PlaybackHost(port)

        host.play(current)
        host.windDownForExit()
        host.play(next)

        // `pause` lives on the core, not on the file, and the iOS core loads
        // paused deliberately — so a source that is merely loaded stays
        // stopped, which reads as the second source in a session being broken.
        assertEquals(listOf(false, true, false), port.pauses)
    }

    @Test
    fun aHeldFileShowsNothingUntilItStarts() = runTest {
        val port = RecordingPlayerPort()
        val host = PlaybackHost(port)

        val held = host.playHeld(current)
        host.onEvent(PlayerEvent.PauseChanged(true))
        host.onEvent(PlayerEvent.Ready(durationSeconds = 60.0))
        host.onEvent(PlayerEvent.PositionChanged(12.0))

        assertEquals(listOf(current), port.loads)
        assertEquals(PlaybackStatus.Loading, host.state.value.status)
        assertEquals(null, host.state.value.durationSeconds)
        assertEquals(setOf(true), port.pauses.toSet())

        host.startHeld(held)

        assertEquals(PlaybackStatus.Playing, host.state.value.status)
        assertEquals(12.0, host.state.value.positionSeconds)
        assertEquals(false, port.pauses.last())
        host.onEvent(PlayerEvent.PositionChanged(13.0))
        assertEquals(13.0, host.state.value.positionSeconds)
    }

    @Test
    fun playAndPauseDuringTheHoldWaitForTheStart() = runTest {
        val port = RecordingPlayerPort()
        val host = PlaybackHost(port)

        val held = host.playHeld(current)
        host.onEvent(PlayerEvent.Ready(durationSeconds = 60.0))
        // Must not start a file that may not be the title.
        host.setPaused(false)
        assertEquals(setOf(true), port.pauses.toSet())
        host.setPaused(true)
        host.startHeld(held)

        assertEquals(PlaybackStatus.Paused, host.state.value.status)
        assertEquals(setOf(true), port.pauses.toSet())
        host.setPaused(false)
        assertEquals(false, port.pauses.last())
    }

    @Test
    fun aSkipDuringTheHoldDoesNotLoseThePlaceTheFileOpensAt() = runTest {
        val port = RecordingPlayerPort()
        val host = PlaybackHost(port)

        val held = host.playHeld(current, startPositionSeconds = 3_600.0)
        host.onEvent(PlayerEvent.Ready(durationSeconds = 7_200.0))
        host.onEvent(PlayerEvent.PositionChanged(3_600.0))
        // Nobody sees the place yet, so these would count from zero.
        host.skipBy(10.0)
        host.seekNearKeyframe(10.0, forward = true)
        host.seekTo(0.0)
        assertEquals(emptyList(), port.seeks)
        assertEquals(0, host.seeksSinceLoad)

        host.startHeld(held)
        assertEquals(3_600.0, host.state.value.positionSeconds)
        host.skipBy(10.0)
        assertEquals(listOf(3_610.0), port.seeks)
        assertEquals(1, host.seeksSinceLoad)
        host.play(next)
        assertEquals(0, host.seeksSinceLoad)
    }

    @Test
    fun aHeldFilesFrameRateIsKnownBeforeItStarts() = runTest {
        val port = RecordingPlayerPort()
        val host = PlaybackHost(port)

        val held = host.playHeld(current)
        host.onEvent(PlayerEvent.VideoFormatChanged(VideoFormat(frameRate = 23.976)))
        assertEquals(23.976, host.heldFrameRate.value)
        assertEquals(null, host.state.value.videoFormat.frameRate)
        host.startHeld(held)
        assertEquals(null, host.heldFrameRate.value)
        assertEquals(23.976, host.state.value.videoFormat.frameRate)

        val dropped = host.playHeld(next)
        host.onEvent(PlayerEvent.VideoFormatChanged(VideoFormat(frameRate = 50.0)))
        host.dropHeld(dropped)
        host.onEvent(PlayerEvent.VideoFormatChanged(VideoFormat(frameRate = 50.0)))
        assertEquals(null, host.heldFrameRate.value)
    }

    @Test
    fun aDroppedFileNeverStartsAndTheNextOnePlays() = runTest {
        val port = RecordingPlayerPort()
        val host = PlaybackHost(port)

        val held = host.playHeld(current)
        host.onEvent(PlayerEvent.Ready(durationSeconds = 9.0))
        host.dropHeld(held)
        host.onEvent(PlayerEvent.PositionChanged(3.0))
        host.setPaused(false)
        host.startHeld(held)

        assertEquals(PlaybackStatus.Idle, host.state.value.status)
        assertEquals(null, host.state.value.durationSeconds)
        assertEquals(setOf(true), port.pauses.toSet())

        host.play(next)
        host.onEvent(PlayerEvent.Ready(durationSeconds = 60.0))
        assertEquals(PlaybackStatus.Playing, host.state.value.status)
        assertEquals(false, port.pauses.last())
    }

    @Test
    fun aHeldFileLeftOrReplacedDoesNotStartLater() = runTest {
        val port = RecordingPlayerPort()
        val host = PlaybackHost(port)

        val left = host.playHeld(current)
        host.windDownForExit()
        host.startHeld(left)
        assertEquals(setOf(true), port.pauses.toSet())

        val replaced = host.playHeld(current)
        val latest = host.playHeld(next)
        host.startHeld(replaced)
        assertEquals(setOf(true), port.pauses.toSet())
        host.startHeld(latest)
        assertEquals(false, port.pauses.last())
        assertEquals(next, host.state.value.current)
    }

    @Test
    fun leavingStillReleasesTheVideoWhenThePauseNeverAnswers() = runTest {
        val port = RecordingPlayerPort()
        val host = PlaybackHost(port)

        host.play(current)
        port.pauseNeverAnswers = true
        // A stuck engine must not keep the viewer in the player: the exit
        // goes on to the release, which has its own bound, and returns.
        host.windDownForExit()

        assertEquals(1, port.videoReleases)
    }

    @Test
    fun playbackRatePublishesThePresenterEcho() = runTest {
        val port = RecordingPlayerPort()
        val host = PlaybackHost(port)
        host.play(current)

        host.setPlaybackRate(1.25)

        assertEquals(listOf(1.25), port.playbackRates)
        assertEquals(1.25, host.state.value.playbackRate)
    }

    @Test
    fun storedSubtitleAppearanceReachesTheCoreAsOneStep() = runTest {
        val port = RecordingPlayerPort()
        val host = PlaybackHost(port)
        host.play(current)

        host.applySubtitleStyle(
            SubtitleStyle(
                scale = 1.5,
                font = "JetBrains Mono",
                outlineWidthPixels = 1.0,
                shadowOffsetPixels = 2.0,
                colorHex = "#FFE45C",
                background = true,
            ),
        )

        assertEquals(
            // Track styling too: the engine starts in neither of its states.
            listOf("scale=1.5", "font=JetBrains Mono", "outline=1.0", "shadow=2.0", "look=#FFE45C,true", "trackStyling=true"),
            port.subtitleCalls,
        )
        assertEquals(1.5, host.state.value.subtitleScale)
        assertEquals("JetBrains Mono", host.state.value.subtitleFont)
    }

    @Test
    fun captionLiftIsClampedBeforeItReachesTheCore() = runTest {
        val port = RecordingPlayerPort()
        val host = PlaybackHost(port)
        host.play(current)

        host.setSubtitleLift(12)
        host.setSubtitleLift(0)
        // A value written by another client, or a future one: the caption must
        // not be sent off the top of the frame.
        host.setSubtitleLift(400)
        host.setSubtitleLift(-10)

        assertEquals(listOf("lift=12", "lift=0", "lift=50", "lift=0"), port.subtitleCalls)
    }

    @Test
    fun leavingReleasesTheVideoChainBeforeTheScreenCanGoAway() = runTest {
        val port = RecordingPlayerPort()
        val host = PlaybackHost(port)

        host.play(current)
        host.windDownForExit()

        // Without this the render surface is torn down while a hardware
        // decoder still holds it, and the two deadlock on the main thread.
        assertEquals(1, port.videoReleases)
        assertEquals(0, port.teardownCount)
    }

    @Test
    fun stateFollowsThePresenterWithoutAScreenAskingItTo() = runTest {
        val port = RecordingPlayerPort()
        val host = PlaybackHost(port)

        host.play(current)
        host.onEvent(PlayerEvent.Ready(durationSeconds = 120.0))

        assertEquals(PlaybackStatus.Playing, host.state.value.status)
        assertEquals(120.0, host.state.value.durationSeconds)
    }

    private class RecordingPlayerPort : PlayerPort {
        val loads = mutableListOf<MediaItem>()
        val pauses = mutableListOf<Boolean>()
        val playbackRates = mutableListOf<Double>()
        val subtitleCalls = mutableListOf<String>()
        var teardownCount = 0
            private set
        var videoReleases = 0
            private set

        override suspend fun load(item: MediaItem) {
            loads += item
        }

        /** An engine whose command queue is stuck: the pause never returns. */
        var pauseNeverAnswers = false

        override suspend fun setPaused(paused: Boolean) {
            pauses += paused
            if (pauseNeverAnswers) awaitCancellation()
        }
        val seeks = mutableListOf<Double>()
        var seekGate: CompletableDeferred<Unit>? = null

        override suspend fun seekTo(positionSeconds: Double) {
            seeks += positionSeconds
            seekGate?.await()
        }
        override suspend fun selectAudioTrack(id: String?) = Unit
        override suspend fun selectSubtitleTrack(id: String?) = Unit
        override suspend fun setPlaybackRate(rate: Double) {
            playbackRates += rate
        }
        override suspend fun setAudioDelay(seconds: Double) = Unit
        override suspend fun setVideoFillsScreen(fills: Boolean) = Unit
        override suspend fun setSubtitleDelay(seconds: Double) = Unit

        // Recorded as an ordered log rather than four lists: applying the
        // stored appearance is one step whose order is the thing worth
        // asserting.
        override suspend fun setSubtitleScale(scale: Double) {
            subtitleCalls += "scale=$scale"
        }

        override suspend fun setSubtitleFont(font: String?) {
            subtitleCalls += "font=$font"
        }

        override suspend fun setSubtitleTrackStyling(keepScript: Boolean) {
            subtitleCalls += "trackStyling=$keepScript"
        }

        override suspend fun setSubtitleOutline(widthPixels: Double) {
            subtitleCalls += "outline=$widthPixels"
        }

        override suspend fun setSubtitleShadow(offsetPixels: Double) {
            subtitleCalls += "shadow=$offsetPixels"
        }

        override suspend fun setSubtitleLook(colorHex: String, background: Boolean) {
            subtitleCalls += "look=$colorHex,$background"
        }

        override suspend fun setSubtitleLift(percent: Int) {
            subtitleCalls += "lift=$percent"
        }

        override suspend fun addSubtitle(url: String, title: String?, lang: String?) = Unit

        override suspend fun releaseVideoOutput() {
            videoReleases += 1
        }

        override suspend fun teardown() {
            teardownCount += 1
        }
    }
}
