package com.lastprojects.halo.tv.player

import android.app.Activity
import android.os.SystemClock
import android.util.Log
import android.view.Display
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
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
 * window a drop would come in to pass.
 */
internal class OutputSettle(
    private val dropWindowMs: Long = DropWindowMs,
    private val steadyMs: Long = SteadyMs,
) {
    private var modeShownAt: Long? = null
    private var dropped = false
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
) : Media3StartHold {
    override suspend fun awaitDisplayFor(frameRate: Double?) {
        if (frameRate == null || !TvPlaybackPreferences.matchFrameRateIn(store)) return
        val display: Display = withContext(Dispatchers.Main.immediate) { activity.window.decorView.display } ?: return
        val current = display.mode.toOption()
        val choice = displayModeFor(display.supportedModes.map { it.toOption() }, current, frameRate) ?: return
        if (choice.id == current.id) return
        // The Dolby formats the output takes now, which it must take again before the start.
        val before = withContext(Dispatchers.IO) { output.secondEngine.dolbyOutputTakes() }
        Log.i(LogTag, "display mode: waiting for ${choice.refreshRate} Hz and the sound output before starting")
        val settle = OutputSettle()
        val started = SystemClock.elapsedRealtime()
        val done = withTimeoutOrNull(SettleMaxMs) {
            while (true) {
                val ready = withContext(Dispatchers.IO) {
                    output.outputIdentityNow() != null && output.secondEngine.dolbyOutputTakes().containsAll(before)
                }
                if (settle.step(SystemClock.elapsedRealtime(), display.mode.modeId == choice.id, ready)) break
                delay(PollMs)
            }
        }
        val waited = SystemClock.elapsedRealtime() - started
        Log.i(LogTag, if (done != null) "display mode: ready after $waited ms" else "display mode: not settled after $waited ms; starting anyway")
    }

    private companion object {
        const val LogTag = "HALO_TV"
        const val PollMs = 150L

        /** Within the second engine's own bound on the hold. */
        const val SettleMaxMs = 9_000L
    }
}
