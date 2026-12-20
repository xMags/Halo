package com.lastprojects.halo.tv

import androidx.compose.animation.core.CubicBezierEasing

/** A property of a rail icon that its selection motion moves. */
internal enum class RailMotionProperty { TranslateY, ScaleX, ScaleY, Rotation }

/**
 * One property's track: its value at rest, then beats of `(ms, value)`, each
 * reached on [RailMotionEase] from the one before.
 */
internal class RailMotionTrack(val rest: Float, vararg val beats: Pair<Int, Float>)

/**
 * The small motion a rail icon plays when its page is selected, the desktop
 * rail's own (`apps/desktop/ui/shell/railMotion.js`, same beats): a small
 * anticipation, an overshoot and a settle, ending where it began so letting go
 * shows no jump. Translations are in the 24-unit icon grid and scale with the
 * drawn icon.
 */
internal enum class TvRailMotion(private val tracks: Map<RailMotionProperty, RailMotionTrack>) {
    Home(
        mapOf(
            RailMotionProperty.TranslateY to RailMotionTrack(0f, 110 to -5f, 220 to 0f, 300 to 0.6f, 380 to 0f),
            RailMotionProperty.ScaleX to RailMotionTrack(1f, 110 to 0.94f, 220 to 1f, 270 to 1.1f, 380 to 1f),
            RailMotionProperty.ScaleY to RailMotionTrack(1f, 110 to 1.08f, 220 to 1f, 270 to 0.88f, 380 to 1f),
        ),
    ),
    Search(
        mapOf(
            RailMotionProperty.Rotation to RailMotionTrack(0f, 120 to -18f, 240 to 8f, 360 to 0f),
            RailMotionProperty.ScaleX to RailMotionTrack(1f, 120 to 1.08f, 360 to 1f),
            RailMotionProperty.ScaleY to RailMotionTrack(1f, 120 to 1.08f, 360 to 1f),
        ),
    ),
    Library(
        mapOf(
            RailMotionProperty.ScaleX to RailMotionTrack(1f, 100 to 0.8f, 220 to 1.12f, 340 to 1f),
            RailMotionProperty.ScaleY to RailMotionTrack(1f, 100 to 1.1f, 220 to 0.94f, 340 to 1f),
        ),
    ),
    Addons(
        // The piece tilts as if lifted, then clicks into place.
        mapOf(
            RailMotionProperty.Rotation to RailMotionTrack(0f, 110 to -14f, 230 to 6f, 340 to 0f),
            RailMotionProperty.ScaleX to RailMotionTrack(1f, 110 to 1.08f, 230 to 0.96f, 340 to 1f),
            RailMotionProperty.ScaleY to RailMotionTrack(1f, 110 to 1.08f, 230 to 0.96f, 340 to 1f),
        ),
    ),
    Settings(
        // One whole turn, overshooting a little: the gear rests where it began.
        mapOf(RailMotionProperty.Rotation to RailMotionTrack(0f, 300 to 372f, 420 to 360f)),
    ),
    ;

    /** How long the motion runs, in ms. */
    val durationMs: Int = tracks.values.maxOf { it.beats.last().first }

    /** The value of [property] at [ms]; [rest] when this motion leaves it alone. */
    fun value(property: RailMotionProperty, ms: Float, rest: Float): Float {
        val track = tracks[property] ?: return rest
        var fromTime = 0f
        var fromValue = track.rest
        for ((time, target) in track.beats) {
            if (ms < time) {
                val progress = ((ms - fromTime) / (time - fromTime)).coerceIn(0f, 1f)
                return fromValue + (target - fromValue) * RailMotionEase.transform(progress)
            }
            fromTime = time.toFloat()
            fromValue = target
        }
        return fromValue
    }
}

/** The beats' curve, the desktop's: a cubic Bezier through (0.25, 0.8) and (0.4, 1). */
private val RailMotionEase = CubicBezierEasing(0.25f, 0.8f, 0.4f, 1f)
