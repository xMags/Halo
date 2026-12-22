package com.lastprojects.halo.player

import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.CoroutineStart
import kotlinx.coroutines.async
import kotlinx.coroutines.awaitCancellation
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.filterNotNull
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withTimeoutOrNull
import kotlin.time.Duration.Companion.seconds
import com.lastprojects.halo.api.PlaybackNotice
import com.lastprojects.halo.api.PlaybackReport
import com.lastprojects.halo.api.PlaybackReportState
import com.lastprojects.halo.api.PlaybackVerdict
import com.lastprojects.halo.api.isServerPlayLink
import com.lastprojects.halo.people.Capabilities

/**
 * Asks the server before one of its own links plays, and tells it while the
 * link plays, on a server with playback rules. Any other link plays unasked.
 *
 * Fails open: a server that does not answer in time holds nothing back, since
 * opening its link asks it again anyway.
 *
 * Called from the main thread. What is sent runs in [scope], which outlives
 * the player, so the server still hears that a screen stopped after it closed.
 */
internal class PlaybackGate(
    private val scope: CoroutineScope,
    private val capabilities: suspend () -> Capabilities,
    /** Null without an account: nothing is asked. */
    private val send: (suspend (PlaybackReport) -> PlaybackVerdict)?,
    private val device: String,
) {
    private class Visit(val link: String) {
        val reportEverySeconds = MutableStateFlow<Int?>(null)
    }

    private var visit: Visit? = null

    /** One at a time and in order: a late "stopped" must not end the screen that started after it. */
    private val sending = Mutex()

    /** Why [link] may not play here now, or null when it may. [takeOver] names a screen to stop first. */
    suspend fun enter(link: String, takeOver: String? = null): PlaybackNotice? {
        visit = null
        if (send == null) return null
        val refusal = withTimeoutOrNull(AskTimeout) {
            if (!asksAbout(link)) return@withTimeoutOrNull null
            val entered = Visit(link)
            visit = entered
            ask(entered, takeOver)
        }
        // Refused, this screen never started, so there is nothing to stop.
        if (refusal != null) visit = null
        return refusal
    }

    /**
     * Reports [link] for as long as it plays, at once when [resting] changes,
     * and returns once another screen has taken its place.
     */
    suspend fun takenOver(link: String, resting: Flow<Boolean>, positionSeconds: () -> Double): PlaybackNotice {
        val current = visit?.takeIf { it.link == link } ?: awaitCancellation()
        var reported = false
        while (true) {
            val every = current.reportEverySeconds.filterNotNull().first()
            withTimeoutOrNull(every.seconds) { resting.first { it != reported } }
            reported = resting.first()
            val state = if (reported) PlaybackReportState.Paused else PlaybackReportState.Playing
            // A report that did not arrive is made up for by the next one.
            val verdict = tell(current, state, positionSeconds()) ?: continue
            if (verdict.refusal != null) {
                if (visit === current) visit = null
                return verdict.refusal
            }
            current.reportEverySeconds.value = verdict.reportEverySeconds
        }
    }

    /** [link] no longer plays here; nothing when another link has started since. */
    fun leave(link: String, positionSeconds: Double) {
        val left = visit?.takeIf { it.link == link } ?: return
        visit = null
        scope.launch(start = CoroutineStart.UNDISPATCHED) {
            tell(left, PlaybackReportState.Stopped, positionSeconds)
        }
    }

    private suspend fun asksAbout(link: String): Boolean {
        val offered = capabilities()
        return offered.playbackRules && isServerPlayLink(link, offered.playLinks)
    }

    /** Asked in [scope]: an answer later than the wait still says how often to report. */
    private suspend fun ask(entered: Visit, takeOver: String?): PlaybackNotice? =
        scope.async(start = CoroutineStart.UNDISPATCHED) {
            val verdict = tell(entered, PlaybackReportState.Start, positionSeconds = 0.0, takeOver)
            entered.reportEverySeconds.value = verdict?.reportEverySeconds
            verdict?.refusal
        }.await()

    /** The server's answer, or null when none came. */
    private suspend fun tell(
        about: Visit,
        state: PlaybackReportState,
        positionSeconds: Double,
        takeOver: String? = null,
    ): PlaybackVerdict? = sending.withLock {
        try {
            withTimeoutOrNull(SendTimeout) {
                send?.invoke(PlaybackReport(about.link, state, device, takeOver, positionSeconds))
            }
        } catch (cancellation: CancellationException) {
            throw cancellation
        } catch (_: Exception) {
            null
        }
    }
}

/** How long a link may wait for the server's answer before it plays anyway. */
private val AskTimeout = 6.seconds

/** A report that hangs must not hold up the ones behind it for longer than this. */
private val SendTimeout = 10.seconds
