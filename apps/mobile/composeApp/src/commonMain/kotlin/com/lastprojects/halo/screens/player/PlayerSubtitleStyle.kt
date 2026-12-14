package com.lastprojects.halo.screens.player

import com.lastprojects.halo.api.SubtitleColor
import com.lastprojects.halo.api.SubtitleOutline
import com.lastprojects.halo.api.UserSettings
import com.lastprojects.halo.player.SubtitleStyle
import kotlin.math.roundToInt

/**
 * The caption appearance is stored as synced preferences and applied to the
 * engine, which are two different vocabularies: the settings document speaks in
 * percentages and named outline weights, and the renderer draws in pixels.
 *
 * Every reading is treated as untrusted. The document is shared with the
 * desktop client and passed through the server with unknown fields intact, so a
 * value out of range is a value another client wrote, not an impossibility.
 */
internal const val MinSubtitleScalePercent = 50
internal const val MaxSubtitleScalePercent = 200

/** How far the shadow is offset when it is on. Off is no offset at all. */
private const val ShadowOffsetPixels = 2.0

internal fun subtitleStyleOf(settings: UserSettings): SubtitleStyle = SubtitleStyle(
    scale = settings.subtitleScalePercent
        ?.coerceIn(MinSubtitleScalePercent, MaxSubtitleScalePercent)
        ?.let { it / 100.0 }
        ?: 1.0,
    font = settings.subtitleFontFamily?.takeIf { it.isNotBlank() },
    outlineWidthPixels = outlineWidthPixels(settings.subtitleOutline),
    // Unset is on, as the desktop shows and applies it: the setting is synced,
    // so an untouched one has to look the same on both.
    shadowOffsetPixels = shadowOffsetPixels(settings.subtitleShadow != false),
    colorHex = subtitleColorHex(settings.subtitleColor),
    background = settings.subtitleBackground == true,
    raisePercent = subtitleRaisePercent(settings.subtitlePositionPercent),
)

/** The viewer's colour, dark box and raise for the line, as the rail edits them. */
internal data class SubtitleLook(
    val color: SubtitleColor = SubtitleColor.White,
    val background: Boolean = false,
    val raisePercent: Int = 0,
)

/** The furthest a line may be raised above its usual place, in percent of the picture's height. */
internal const val MaxSubtitleRaisePercent = 30

/** The desktop's three text colours (`core/subtitles/SubtitleLook.h`); unset or unknown is white. */
internal fun subtitleColorHex(color: SubtitleColor?): String = when (color) {
    SubtitleColor.Yellow -> "#FFE45C"
    SubtitleColor.Grey -> "#C8C8C8"
    SubtitleColor.White, null -> SubtitleStyle.DefaultColorHex
}

internal fun subtitleRaisePercent(stored: Int?): Int = (stored ?: 0).coerceIn(0, MaxSubtitleRaisePercent)

/**
 * Where the line rests: the viewer's raise, or higher while the controls are
 * up and would cover it. Never both added: a line already raised past the
 * controls stays put when they appear.
 */
internal fun subtitleLiftPercent(raisePercent: Int, chromeLiftPercent: Int, chromeVisible: Boolean): Int =
    if (chromeVisible) maxOf(raisePercent, chromeLiftPercent) else raisePercent

internal fun shadowOffsetPixels(shadow: Boolean): Double = if (shadow) ShadowOffsetPixels else 0.0

/**
 * A null outline is "not chosen", which is the renderer's own weight, and is
 * deliberately not the same as [SubtitleOutline.None]. The widths are the
 * desktop's, so one synced choice draws the same outline on both.
 */
internal fun outlineWidthPixels(outline: SubtitleOutline?): Double = when (outline) {
    SubtitleOutline.None -> 0.0
    SubtitleOutline.Thin -> 1.5
    SubtitleOutline.Normal -> SubtitleStyle.DefaultOutlineWidthPixels
    SubtitleOutline.Thick -> 4.5
    null -> SubtitleStyle.DefaultOutlineWidthPixels
}

/**
 * What the player writes back after the viewer changes it. Only the two the
 * rail can edit: outline and shadow are set elsewhere and reading them back
 * from the engine would let the player rewrite settings it never touched.
 */
internal data class SubtitlePreference(val scale: Double, val font: String?)

internal fun UserSettings.withSubtitlePreference(preference: SubtitlePreference): UserSettings =
    withSubtitleScalePercent(
        (preference.scale * 100.0).roundToInt().coerceIn(MinSubtitleScalePercent, MaxSubtitleScalePercent),
    ).withSubtitleFontFamily(preference.font)
