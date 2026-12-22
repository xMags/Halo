package com.lastprojects.halo.player

import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.ExperimentalCoroutinesApi
import kotlinx.coroutines.async
import kotlinx.coroutines.awaitCancellation
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.test.TestScope
import kotlinx.coroutines.test.advanceTimeBy
import kotlinx.coroutines.test.currentTime
import kotlinx.coroutines.test.runCurrent
import kotlinx.coroutines.test.runTest
import com.lastprojects.halo.api.PlaybackNotice
import com.lastprojects.halo.api.PlaybackReport
import com.lastprojects.halo.api.PlaybackReportState
import com.lastprojects.halo.api.PlaybackVerdict
import com.lastprojects.halo.people.Capabilities
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNull
import kotlin.test.assertTrue

private const val PlayLinks = "https://halo.example/play/"
private const val Link = "${PlayLinks}one"
private val Rules = Capabilities(playbackRules = true, playLinks = PlayLinks)
private val OtherScreen = PlaybackNotice("screens", "Playing on TV", "", "Playing on TV")

@OptIn(ExperimentalCoroutinesApi::class)
class PlaybackGateTest {
    private val reports = mutableListOf<PlaybackReport>()
    private var answer: suspend (PlaybackReport) -> PlaybackVerdict = { PlaybackVerdict(reportEverySeconds = 30) }

    private fun TestScope.gate(offered: Capabilities = Rules) = PlaybackGate(
        scope = backgroundScope,
        capabilities = { offered },
        send = { report ->
            reports += report
            answer(report)
        },
        device = "Phone",
    )

    @Test
    fun onlyTheServersOwnLinksAreAskedAbout() = runTest {
        assertNull(gate().enter("https://cdn.example/a.mkv"))
        assertNull(gate(Capabilities()).enter(Link))
        assertTrue(reports.isEmpty())
    }

    @Test
    fun aRefusedScreenHasNothingToStop() = runTest {
        answer = { PlaybackVerdict(refusal = OtherScreen) }
        val gate = gate()

        assertEquals(OtherScreen, gate.enter(Link))
        gate.leave(Link, positionSeconds = 0.0)
        runCurrent()

        assertEquals(listOf(PlaybackReportState.Start), reports.map { it.state })
    }

    @Test
    fun takingOverNamesTheScreenToStop() = runTest {
        gate().enter(Link, takeOver = "tv")
        assertEquals("tv", reports.single().takeOver)
    }

    @Test
    fun aServerThatFailsOrHangsHoldsNothingBack() = runTest {
        answer = { error("offline") }
        assertNull(gate().enter(Link))

        answer = { awaitCancellation() }
        assertNull(gate().enter(Link))
        assertEquals(6_000L, currentTime)
    }

    @Test
    fun aLateAnswerStillSaysHowOftenToReport() = runTest {
        val late = CompletableDeferred<PlaybackVerdict>()
        answer = { if (it.state == PlaybackReportState.Start) late.await() else PlaybackVerdict(reportEverySeconds = 30) }
        val gate = gate()
        assertNull(gate.enter(Link))
        backgroundScope.async { gate.takenOver(Link, MutableStateFlow(false)) { 7.0 } }

        late.complete(PlaybackVerdict(reportEverySeconds = 30))
        advanceTimeBy(30_001)

        assertEquals(PlaybackReportState.Playing, reports.last().state)
        assertEquals(7.0, reports.last().positionSeconds)
    }

    @Test
    fun aPauseIsReportedAtOnceAndPlaybackOnTime() = runTest {
        val gate = gate()
        val resting = MutableStateFlow(false)
        gate.enter(Link)
        backgroundScope.async { gate.takenOver(Link, resting) { 0.0 } }

        advanceTimeBy(10_000)
        assertEquals(1, reports.size)
        resting.value = true
        runCurrent()
        assertEquals(PlaybackReportState.Paused, reports.last().state)

        advanceTimeBy(30_001)
        assertEquals(3, reports.size)
    }

    @Test
    fun anotherScreenTakingOverEndsTheVisit() = runTest {
        val gate = gate()
        gate.enter(Link)
        answer = { PlaybackVerdict(refusal = OtherScreen) }
        val takenOver = backgroundScope.async { gate.takenOver(Link, MutableStateFlow(false)) { 0.0 } }

        advanceTimeBy(30_001)
        assertEquals(OtherScreen, takenOver.await())
        gate.leave(Link, positionSeconds = 0.0)
        runCurrent()

        assertFalse(reports.any { it.state == PlaybackReportState.Stopped })
    }

    @Test
    fun leavingAnOlderLinkDoesNotStopTheOneThatFollowedIt() = runTest {
        val gate = gate()
        gate.enter(Link)
        gate.enter("${PlayLinks}two")
        gate.leave(Link, positionSeconds = 0.0)
        runCurrent()
        assertFalse(reports.any { it.state == PlaybackReportState.Stopped })

        gate.leave("${PlayLinks}two", positionSeconds = 61.0)
        runCurrent()
        assertEquals(PlaybackReportState.Stopped, reports.last().state)
        assertEquals(61.0, reports.last().positionSeconds)
    }
}
