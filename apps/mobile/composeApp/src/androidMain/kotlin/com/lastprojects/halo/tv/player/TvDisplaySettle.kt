package com.lastprojects.halo.tv.player

import android.app.Activity
import android.os.SystemClock
import android.util.Log
import android.view.Display
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull
import com.lastprojects.halo.player.Media3StartHold
import com.lastprojects.halo.storage.KeyValueStore

/**
 * What the wait for the display has seen of the HDMI sound output after a
 * mode switch, and whether the file may start. Pure, so the rule is tested.
 *
 * A display mode switch drops the HDMI link on many TVs, and the sound
 * output with it, a moment after the new mode is reported (two seconds on a
 * Fire TV Cube) and for a second or two. A sound output opened before that
 * is lost: the sound goes, or comes back as plain stereo. So the start waits
 * for the drop and the return, or, on a TV whose output stays, for the
 * window a drop would come in to pass ([dropWindowMs], short on a TV already
 * known to keep its output: [DisplaySwitchMemory]).
 */
internal class OutputSettle(
    private val dropWindowMs: Long = DropWindowMs,
    private val steadyMs: Long = SteadyMs,
) {
    private var modeShownAt: Long? = null

    /** Whether the output went away after the switch. */
    var dropped = false
        private set
    private var backSince: Long? = null

    /**
     * One look at [nowMs]: whether the display shows the wanted mode yet and
     * whether the sound output is there with the formats it took before.
     * True once the file may start.
     */
    fun step(nowMs: Long, modeShown: Boolean, outputReady: Boolean): Boolean {
        if (!modeShown) return false
        val shownAt = modeShownAt ?: nowMs.also { modeShownAt = it }
        if (!outputReady) {
            dropped = true
            backSince = null
            return false
        }
        if (!dropped) return nowMs - shownAt >= dropWindowMs
        val since = backSince ?: nowMs.also { backSince = it }
        return nowMs - since >= steadyMs
    }

    companion object {
        /** How long after the new mode shows a drop of the output may still come. */
        const val DropWindowMs = 3_500L

        /** How long a returned output must stay before it is trusted. */
        const val SteadyMs = 750L
    }
}

/**
 * Whether the sound output is there, looked at again and again across a mode
 * switch. A TV playing through its own speakers lists no HDMI output at all,
 * so one is only missed once it has been seen. Pure, like [OutputSettle].
 */
internal class OutputPresence(identity: String?, private val formats: Set<PassthroughFormat>) {
    private var seen = identity != null

    /** One look: the output's [identity] and the [formats] it takes now. */
    fun isThere(identity: String?, formats: Set<PassthroughFormat>): Boolean {
        if (identity != null) seen = true
        return (identity != null || !seen) && formats.containsAll(this.formats)
    }
}

/**
 * Whether this TV keeps its sound output through a display mode switch, so
 * its files need not wait for a drop that never comes. Believed after
 * [StaysNeeded] switches without a drop, and forgotten at the first drop or
 * for another output. On this device only, never synced.
 */
internal class DisplaySwitchMemory(private val store: KeyValueStore) {
    /** True when [output] (null: none listed, as with a TV's own speakers) is known to stay. */
    fun stays(output: String?): Boolean = staysSeen(output) >= StaysNeeded

    fun recordStayed(output: String?) {
        val seen = (staysSeen(output) + 1).coerceAtMost(StaysNeeded)
        store.write(StoreKey, listOf(StoredVersion, nameOf(output), seen).joinToString("\n"))
    }

    fun recordDropped() = store.delete(StoreKey)

    /** 0 for another output, nothing stored or anything malformed. */
    private fun staysSeen(output: String?): Int {
        val lines = store.read(StoreKey)?.split('\n') ?: return 0
        if (lines.size != 3 || lines[0] != StoredVersion || lines[1] != nameOf(output)) return 0
        return lines[2].toIntOrNull()?.coerceIn(0, StaysNeeded) ?: 0
    }

    private fun nameOf(output: String?): String = output ?: "none"

    companion object {
        const val StoreKey = "halo.tv.displaySwitch.v1"

        /** One quiet switch may be luck: a drop can come late. */
        const val StaysNeeded = 2
        private const val StoredVersion = "v1"
    }
}

/**
 * Holds a second-engine file's start until the display shows the mode for
 * its frame rate and the HDMI sound output has come back from the switch
 * ([OutputSettle]), so the film starts once, with its sound sent on as it
 * should be. The screen's frame-rate matching asks for the mode, as the rate
 * arrives; this only waits. Nothing to wait for when frame rate matching is
 * off or the display already shows a fitting mode.
 */
internal class TvDisplaySettle(
    private val activity: Activity,
    private val store: KeyValueStore,
    private val output: TvAudioOutput,
    /** The activity's, for the watch that goes on after an early start. */
    private val scope: CoroutineScope,
) : Media3StartHold {
    private val switches = DisplaySwitchMemory(store)

    override suspend fun awaitDisplayFor(frameRate: Double?) {
        if (frameRate == null || !TvPlaybackPreferences.matchFrameRateIn(store)) return
        val display: Display = withContext(Dispatchers.Main.immediate) { activity.window.decorView.display } ?: return
        val current = display.mode.toOption()
        val choice = displayModeFor(display.supportedModes.map { it.toOption() }, current, frameRate) ?: return
        if (choice.id == current.id) return

        val before = readOutput()
        val presence = OutputPresence(before.identity, before.formats)
        val knownToStay = withContext(Dispatchers.IO) { switches.stays(before.identity) }
        Log.i(
            LogTag,
            "display mode: waiting for ${choice.refreshRate} Hz" +
                if (knownToStay) "; the sound output stays on this TV" else " and the sound output before starting",
        )

        val settle = OutputSettle(dropWindowMs = if (knownToStay) KnownToStayMs else OutputSettle.DropWindowMs)
        val started = SystemClock.elapsedRealtime()
        val done = withTimeoutOrNull(SettleMaxMs) {
            while (!settle.step(SystemClock.elapsedRealtime(), display.mode.modeId == choice.id, isThere(presence))) {
                delay(PollMs)
            }
        } != null
        val waited = SystemClock.elapsedRealtime() - started
        Log.i(LogTag, if (done) "display mode: ready after $waited ms" else "display mode: not settled after $waited ms; starting anyway")

        when {
            settle.dropped -> withContext(Dispatchers.IO) { switches.recordDropped() }
            !done -> Unit
            knownToStay -> scope.launch { watchForLateDrop(presence) }
            // An output that changed meanwhile says nothing about either.
            readOutput().identity == before.identity -> withContext(Dispatchers.IO) { switches.recordStayed(before.identity) }
        }
    }

    /**
     * After an early start: the output going away after all (another TV on
     * the same box) makes the next file wait for it again.
     */
    private suspend fun watchForLateDrop(presence: OutputPresence) {
        val until = SystemClock.elapsedRealtime() + OutputSettle.DropWindowMs
        while (SystemClock.elapsedRealtime() < until) {
            delay(PollMs)
            if (isThere(presence)) continue
            Log.i(LogTag, "display mode: the sound output dropped after the start; files wait for it again")
            withContext(Dispatchers.IO) { switches.recordDropped() }
            return
        }
    }

    private class OutputReading(val identity: String?, val formats: Set<PassthroughFormat>)

    private suspend fun readOutput(): OutputReading = withContext(Dispatchers.IO) {
        OutputReading(output.outputIdentityNow(), output.secondEngine.dolbyOutputTakes())
    }

    private suspend fun isThere(presence: OutputPresence): Boolean {
        val now = readOutput()
        return presence.isThere(now.identity, now.formats)
    }

    private companion object {
        const val LogTag = "HALO_TV"
        const val PollMs = 150L

        /** Within the second engine's own bound on the hold. */
        const val SettleMaxMs = 9_000L

        /** After the new mode shows, on a TV whose sound output stays: the picture's own settling. */
        const val KnownToStayMs = 500L
    }
}
