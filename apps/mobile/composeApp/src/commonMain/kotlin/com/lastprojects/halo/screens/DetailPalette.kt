package com.lastprojects.halo.screens

import androidx.compose.runtime.Composable
import androidx.compose.runtime.Immutable
import androidx.compose.runtime.ReadOnlyComposable
import androidx.compose.ui.graphics.Color
import com.lastprojects.halo.ui.LocalHaloPalette

/**
 * The title page's own palette, the desktop's `DetailPalette.qml` value for
 * value: inks, glass and fades tuned for sitting on the title's art. Light
 * frosts the art white under a pale ground, with dark ink and a dark main
 * button. Badges and play circles sit on posters and stills, so they stay
 * dark in both schemes and are not here.
 */
@Immutable
internal class DetailPalette private constructor(val light: Boolean) {
    val ground: Color = if (light) Color(0xFFF4F6FA) else Color(0xFF0B0B0D)
    val ink: Color = if (light) Color(0xFF0E1220) else Color(0xFFF5F5F7)

    /** The main button's label: the page turned over. */
    val inkInverse: Color = if (light) Color.White else Color(0xFF0B0B0D)

    fun inkAt(alpha: Float): Color = ink.copy(alpha = alpha)
    fun groundAt(alpha: Float): Color = ground.copy(alpha = alpha)

    val glassFill: Color = if (light) Color.White.copy(alpha = 0.6f) else Color(0x7A16161A)
    val glassEdge: Color = if (light) Slate.copy(alpha = 0.09f) else Color.White.copy(alpha = 0.10f)
    val glassLine: Color = if (light) Slate.copy(alpha = 0.08f) else Color.White.copy(alpha = 0.09f)
    val goldLow: Color = if (light) Color(0xFFA87812) else Color(0xFFC79A2E)
    val goldHigh: Color = if (light) Color(0xFFD9A520) else Color(0xFFF8E7A6)

    /** Laid over the blurred art behind the whole page. */
    val backdropDim: Color = if (light) Color(0xFFF4F6FA).copy(alpha = 0.82f) else Color(0xFF08080A).copy(alpha = 0.62f)

    /** The hero's left-to-right wash at its four stops (0, 0.34, 0.62, 1). */
    val heroScrim: List<Color> = if (light) {
        listOf(groundAt(0.94f), groundAt(0.76f), groundAt(0.18f), groundAt(0.28f))
    } else {
        listOf(groundAt(0.86f), groundAt(0.52f), groundAt(0.1f), groundAt(0.32f))
    }

    /** Placeholder behind a still or a portrait that has not come. */
    val art: Color = if (light) Slate.copy(alpha = 0.04f) else Color.White.copy(alpha = 0.05f)

    /** The episode the viewer is on. */
    val current: Color = if (light) Slate.copy(alpha = 0.03f) else Color.White.copy(alpha = 0.05f)
    val meterTrack: Color = if (light) Slate.copy(alpha = 0.09f) else Color.White.copy(alpha = 0.1f)
    val barTrack: Color = if (light) Slate.copy(alpha = 0.14f) else Color.White.copy(alpha = 0.2f)
    val certStroke: Color = if (light) Slate.copy(alpha = 0.35f) else Color.White.copy(alpha = 0.35f)
    val round: Color = if (light) Color.White.copy(alpha = 0.7f) else Color.White.copy(alpha = 0.12f)
    val roundOn: Color = inkAt(0.92f)
    val browse: Color = if (light) Slate.copy(alpha = 0.06f) else Color.White.copy(alpha = 0.1f)
    val compactFill: Color = if (light) Color(0xFFF4F6FA).copy(alpha = 0.72f) else Color(0x99101014)

    companion object {
        /** The desktop's ink for washes and lines on the light page, rgb(14, 18, 32). */
        private val Slate = Color(0xFF0E1220)

        private val Dark = DetailPalette(light = false)
        private val Light = DetailPalette(light = true)

        /** The title page's palette for the scheme in force. */
        val current: DetailPalette
            @Composable @ReadOnlyComposable get() = if (LocalHaloPalette.current.isDark) Dark else Light
    }
}
