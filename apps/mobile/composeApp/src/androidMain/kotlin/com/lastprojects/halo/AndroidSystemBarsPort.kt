package com.lastprojects.halo

import android.app.Activity
import android.os.Build
import androidx.compose.ui.graphics.toArgb
import androidx.core.view.WindowCompat
import com.lastprojects.halo.ui.HaloPalette
import com.lastprojects.halo.ui.HaloScheme
import com.lastprojects.halo.ui.SystemBarsPort

/**
 * Light or dark bar icons for the activity's window. From Android 15 the app
 * draws edge to edge, so the bars are transparent over its own screen and only
 * the icons change. Before that the bars keep their own fill, so it is painted
 * the scheme's background too: dark icons on the theme's black bar would not
 * show at all.
 */
internal class AndroidSystemBarsPort(private val activity: Activity) : SystemBarsPort {
    override fun showOver(scheme: HaloScheme) {
        val window = activity.window
        val light = scheme == HaloScheme.Light
        val insets = WindowCompat.getInsetsController(window, window.decorView)
        insets.isAppearanceLightStatusBars = light
        insets.isAppearanceLightNavigationBars = light
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.VANILLA_ICE_CREAM) {
            val fill = HaloPalette.of(scheme).background.toArgb()
            @Suppress("DEPRECATION")
            window.statusBarColor = fill
            @Suppress("DEPRECATION")
            window.navigationBarColor = fill
        }
    }
}
