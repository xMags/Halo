package com.lastprojects.halo.ui

import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.remember
import androidx.compose.runtime.staticCompositionLocalOf

/**
 * The device's status bar (and, on Android, navigation bar) icons: light ones
 * over a dark screen, dark ones over a light screen. The platform answers it;
 * nothing here hides or shows the bars, which stays with the player.
 *
 * Main thread only, as every caller is in composition.
 */
interface SystemBarsPort {
    /** Draws the bars' icons to read over a screen in [scheme]. */
    fun showOver(scheme: HaloScheme)
}

object NoSystemBars : SystemBarsPort {
    override fun showOver(scheme: HaloScheme) = Unit
}

/**
 * Which scheme the bars are drawn over, as a stack of requests: the app root
 * asks for its own scheme, and a screen held dark in both schemes (the player,
 * sign-in) asks for dark while it is on screen. The newest request wins, and
 * removing it hands the bars back to the one under it, so a screen never has
 * to know what was there before it.
 *
 * Main thread only.
 */
class SystemBarSchemes(private val port: SystemBarsPort) {
    /** One screen's ask. Made freely; it counts only between [add] and [remove]. */
    class Request(scheme: HaloScheme) {
        internal var scheme: HaloScheme = scheme
    }

    private val requests = mutableListOf<Request>()
    private var applied: HaloScheme? = null

    fun add(request: Request) {
        if (request in requests) return
        requests += request
        apply()
    }

    fun update(request: Request, scheme: HaloScheme) {
        if (request.scheme == scheme) return
        request.scheme = scheme
        if (request in requests) apply()
    }

    fun remove(request: Request) {
        if (requests.remove(request)) apply()
    }

    private fun apply() {
        val scheme = requests.lastOrNull()?.scheme ?: return
        if (scheme == applied) return
        applied = scheme
        port.showOver(scheme)
    }
}

/** Null outside the phone app's root, which leaves the bars as the platform drew them. */
val LocalSystemBarSchemes = staticCompositionLocalOf<SystemBarSchemes?> { null }

/** Asks for the bars to read over [scheme] for as long as this is composed. */
@Composable
fun SystemBarScheme(scheme: HaloScheme) {
    val schemes = LocalSystemBarSchemes.current ?: return
    // Added from an effect, not during composition, so a composition that is
    // thrown away never leaves a request behind.
    val request = remember(schemes) { SystemBarSchemes.Request(scheme) }
    SideEffect { schemes.update(request, scheme) }
    DisposableEffect(schemes, request) {
        schemes.add(request)
        onDispose { schemes.remove(request) }
    }
}

/**
 * A screen drawn dark whatever the app's scheme: video and the sign-in stage
 * are dark by design, so their chrome is too, and so are the bars over them.
 */
@Composable
fun AlwaysDark(content: @Composable () -> Unit) {
    HaloTheme(HaloScheme.Dark) {
        SystemBarScheme(HaloScheme.Dark)
        content()
    }
}
