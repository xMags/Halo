package com.lastprojects.halo.ui

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.Immutable
import androidx.compose.runtime.ReadOnlyComposable
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

/** Which of the two palettes a part of the app is drawn in. */
enum class HaloScheme { Dark, Light }

/**
 * One complete set of the app's colours. There are exactly two, [Dark] and
 * [Light]; screens never build their own. Read through [HaloColors], which
 * answers from the palette of the nearest [HaloTheme].
 *
 * The light values follow the desktop app's light palette
 * (`apps/desktop/app/theme/Palette.cpp`), mapped onto these token names, so
 * the two apps read as one product in either scheme.
 */
@Immutable
class HaloPalette private constructor(
    val scheme: HaloScheme,
    val background: Color,
    val surface: Color,
    val surfaceHigh: Color,
    val border: Color,
    val text: Color,
    val textDim: Color,
    val textMeta: Color,
    val textFaint: Color,
    val accent: Color,
    val accentLight: Color,
    /** The Halo mark's H: the brighter blue on dark, the deeper one on light. */
    val accentFill: Color,
    val danger: Color,
    val success: Color,
    val primary: Color,
    val primaryShade: Color,
    val onPrimary: Color,
    val onAccent: Color,
    val glass: Color,
    val glassBorder: Color,
    val hairline: Color,
    val fieldFill: Color,
    val tabBarTint: Color,
    val sheetTint: Color,
    val overlayPill: Color,
    /** Text on [overlayPill]: light in both schemes, as the pill is dark in both. */
    val onOverlayPill: Color,
    /** An add-on logo's plate: dark in both schemes, as add-on logos are drawn for a dark ground. */
    val logoPlate: Color,
    /** The add-ons glyph shown on [logoPlate] when an add-on has no logo. */
    val onLogoPlate: Color,
    val gold: Color,
    val panelSunken: Color,
    val dangerFill: Color,
    val dangerBorder: Color,
) {
    val isDark: Boolean get() = scheme == HaloScheme.Dark

    /**
     * A tint laid on the page (a track, a quiet fill, a divider): white over
     * the dark ground, the light scheme's slate over the light one. The light
     * wash is a fifth weaker, as the desktop's light fills are, because dark
     * on pale reads stronger than pale on dark at the same alpha.
     */
    fun wash(alpha: Float): Color =
        if (isDark) Color.White.copy(alpha = alpha) else LightWash.copy(alpha = alpha * 0.8f)

    /** A text field's well: a quiet lift in the dark scheme, a grey well with an edge on the light one's white cards. */
    val inputFill: Color get() = if (isDark) Color.White.copy(alpha = 0.06f) else LightWash.copy(alpha = 0.05f)
    val inputEdge: Color get() = if (isDark) Color.Transparent else LightWash.copy(alpha = 0.14f)

    /** The selected segment of a segmented control: lifted in the dark scheme, paper white in the light one. */
    val segmentThumb: Color get() = if (isDark) Color.White.copy(alpha = 0.16f) else Color.White

    /** The title page's hero wash: from a light veil at the top into the page's own ground. */
    val heroScrim: List<Color> = listOf(
        background.copy(alpha = 0.25f),
        background.copy(alpha = 0f),
        background.copy(alpha = 0.85f),
        background,
    )

    internal val type = HaloTypeStyles(text = text, textDim = textDim)

    companion object {
        /** The desktop's light-scheme ink for fills and lines, rgb(16, 24, 40). */
        private val LightWash = Color(red = 16f / 255f, green = 24f / 255f, blue = 40f / 255f)

        val Dark = HaloPalette(
            scheme = HaloScheme.Dark,
            background = Color(0xFF0A0C11),
            surface = Color(0xFF14161D),
            surfaceHigh = Color(0xFF1C202A),
            border = Color(0xFF252A35),
            text = Color(0xFFF4F6FB),
            textDim = Color(0xFF8B93A5),
            textMeta = Color(0xFFC7CDD9),
            textFaint = Color(0xFF6F7789),
            accent = Color(0xFF0A84FF),
            accentLight = Color(0xFF4CC2FF),
            accentFill = Color(0xFF4CC2FF),
            danger = Color(0xFFFF6B6B),
            success = Color(0xFF5DD39E),
            primary = Color.White,
            primaryShade = Color(0xFFDDE2EC),
            onPrimary = Color.Black,
            onAccent = Color.White,
            glass = Color(red = 1f, green = 1f, blue = 1f, alpha = 0.07f),
            glassBorder = Color(red = 1f, green = 1f, blue = 1f, alpha = 0.11f),
            hairline = Color(red = 1f, green = 1f, blue = 1f, alpha = 0.11f),
            fieldFill = Color(red = 1f, green = 1f, blue = 1f, alpha = 0.09f),
            tabBarTint = Color(red = 15f / 255f, green = 17f / 255f, blue = 23f / 255f, alpha = 0.72f),
            sheetTint = Color(red = 20f / 255f, green = 22f / 255f, blue = 30f / 255f, alpha = 0.72f),
            overlayPill = Color(red = 5f / 255f, green = 7f / 255f, blue = 12f / 255f, alpha = 0.82f),
            onOverlayPill = Color(0xFFF4F6FB),
            logoPlate = Color(0xFF1C1B2B),
            onLogoPlate = Color(0xFFECEEF2),
            gold = Color(0xFFFFD479),
            panelSunken = Color(0xFF11131A),
            dangerFill = Color(0xFF24161A),
            dangerBorder = Color(0xFF5A2A2E),
        )

        val Light = HaloPalette(
            scheme = HaloScheme.Light,
            background = Color(0xFFF4F6FA),
            surface = Color.White,
            surfaceHigh = Color(0xFFEBEEF4),
            border = Color(0xFFDCE0E8),
            text = Color(0xFF0E1220),
            textDim = Color(0xFF5D6577),
            textMeta = Color(0xFF3B4354),
            textFaint = Color(0xFF8A92A3),
            accent = Color(0xFF0070E0),
            accentLight = Color(0xFF3FA2FF),
            accentFill = Color(0xFF0070E0),
            danger = Color(0xFFD1343B),
            success = Color(0xFF13875A),
            // The light scheme's strong button is ink on paper, the dark
            // scheme's white button turned over.
            primary = Color(0xFF0E1220),
            primaryShade = Color(0xFF2A3040),
            onPrimary = Color.White,
            onAccent = Color.White,
            glass = Color(red = 1f, green = 1f, blue = 1f, alpha = 0.72f),
            glassBorder = Color(red = 16f / 255f, green = 24f / 255f, blue = 40f / 255f, alpha = 0.08f),
            hairline = Color(red = 16f / 255f, green = 24f / 255f, blue = 40f / 255f, alpha = 0.08f),
            fieldFill = Color(red = 16f / 255f, green = 24f / 255f, blue = 40f / 255f, alpha = 0.05f),
            tabBarTint = Color(red = 244f / 255f, green = 246f / 255f, blue = 250f / 255f, alpha = 0.78f),
            sheetTint = Color(red = 250f / 255f, green = 251f / 255f, blue = 253f / 255f, alpha = 0.82f),
            // Sits on artwork, not on the page, so it stays smoked in both schemes.
            overlayPill = Color(red = 5f / 255f, green = 7f / 255f, blue = 12f / 255f, alpha = 0.82f),
            onOverlayPill = Color(0xFFF4F6FB),
            logoPlate = Color(0xFF1C1B2B),
            onLogoPlate = Color(0xFFECEEF2),
            gold = Color(0xFFA45F00),
            panelSunken = Color(0xFFEEF1F6),
            dangerFill = Color(0xFFFDEAEA),
            dangerBorder = Color(0xFFEDB3B5),
        )

        fun of(scheme: HaloScheme): HaloPalette = when (scheme) {
            HaloScheme.Dark -> Dark
            HaloScheme.Light -> Light
        }
    }
}

/** The palette in force. Dark unless a [HaloTheme] says otherwise, so the TV and previews stay as they were. */
val LocalHaloPalette = staticCompositionLocalOf { HaloPalette.Dark }

/**
 * The app's colour tokens, answered from the palette of the nearest
 * [HaloTheme]. Read them during composition; code that runs outside it (a draw
 * lambda, a value kept in `remember`) reads the colour first and passes it in.
 */
object HaloColors {
    val Background: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.background
    val Surface: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.surface
    val SurfaceHigh: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.surfaceHigh
    val Border: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.border
    val Text: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.text
    val TextDim: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.textDim
    val Accent: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.accent
    val AccentFill: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.accentFill

    /**
     * The light end of the accent. Only ever the far stop of a gradient that
     * starts at [Accent] (a progress fill, a throughput bar) so that a moving
     * figure reads as lit rather than flat. Never a text or icon colour.
     */
    val AccentLight: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.accentLight

    /**
     * The accent as text or an icon (links, kickers, a marked bookmark): the
     * light accent on the dark page, the deep one on the light page, where the
     * light one is too faint to read. The desktop's accent ink, both schemes.
     */
    val AccentInk: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.let { if (it.isDark) it.accentLight else it.accent }
    val Danger: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.danger
    val Success: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.success

    /** The strong button's fill: white in the dark scheme, ink in the light one. */
    val Primary: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.primary

    /**
     * The bottom stop of a strong button's fill. Paired with [Primary] it gives
     * the button a lit top edge; a flat one reads as a disabled surface at
     * this size.
     */
    val PrimaryShade: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.primaryShade
    val OnPrimary: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.onPrimary
    val OnAccent: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.onAccent
    val Glass: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.glass
    val GlassBorder: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.glassBorder
    val Hairline: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.hairline
    val FieldFill: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.fieldFill
    val TabBarTint: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.tabBarTint
    val SheetTint: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.sheetTint

    /** A smoked pill laid over artwork; the same in both schemes, as the art is. */
    val OverlayPill: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.overlayPill
    val OnOverlayPill: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.onOverlayPill
    val LogoPlate: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.logoPlate
    val OnLogoPlate: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.onLogoPlate
    val Gold: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.gold

    /** Secondary line under a title: dot-separated metadata, chip values. */
    val TextMeta: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.textMeta

    /** A step under [TextDim], for captions that only label a scale or a count. */
    val TextFaint: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.textFaint

    /** A panel sunk a shade below [Surface], such as the Downloads queue. */
    val PanelSunken: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.panelSunken

    /** The fill and edge of a destructive button that is not the only thing on its surface. */
    val DangerFill: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.dangerFill
    val DangerBorder: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.dangerBorder

    /** A text field's fill and edge. */
    val InputFill: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.inputFill
    val InputEdge: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.inputEdge

    /** The selected segment of a segmented control. */
    val SegmentThumb: Color @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.segmentThumb

    /** See [HaloPalette.wash]. */
    @Composable
    @ReadOnlyComposable
    fun wash(alpha: Float): Color = LocalHaloPalette.current.wash(alpha)
}

/**
 * Colours that exist only inside the player. They are darker and more opaque
 * than the app's glass system on purpose: the player's chrome sits over moving
 * video rather than over the app canvas, so it has to stay legible against an
 * arbitrary frame instead of blending with a known background. The player is
 * dark in both schemes, so these never change with the theme.
 *
 * Kept apart from [HaloColors] so nothing outside the player reaches for them.
 */
object HaloPlayerColors {
    /** Vertical wash behind the top bar. */
    val ScrimTop = Color(red = 4f / 255f, green = 5f / 255f, blue = 8f / 255f, alpha = 0.72f)

    /** Vertical wash behind the bottom bar; heavier, it carries more controls. */
    val ScrimBottom = Color(red = 4f / 255f, green = 5f / 255f, blue = 8f / 255f, alpha = 0.82f)

    // One smoked glass in four densities. Which one a control gets tracks how
    // much it has to survive being over a bright frame: a lone circular button
    // needs more cover than a chip sitting in a row of them, and the utility
    // pill holds three targets so it carries the most.
    /** Seek buttons. */
    val SeekButtonFill = Color(red = 9f / 255f, green = 11f / 255f, blue = 16f / 255f, alpha = 0.72f)

    /** State chips. */
    val ChipFill = Color(red = 9f / 255f, green = 11f / 255f, blue = 16f / 255f, alpha = 0.62f)

    /** Standalone circular buttons, such as back. */
    val CircleButtonFill = Color(red = 9f / 255f, green = 11f / 255f, blue = 16f / 255f, alpha = 0.50f)

    /** The three-button utility pill. */
    val UtilityPillFill = Color(red = 9f / 255f, green = 11f / 255f, blue = 16f / 255f, alpha = 0.68f)

    /** Play/pause needs the strongest cover because no edge scrim sits behind it. */
    val PlayButtonFill = Color(red = 9f / 255f, green = 11f / 255f, blue = 16f / 255f, alpha = 0.76f)

    /** Audio/subtitles/speed rail. */
    val RailFill = Color(red = 18f / 255f, green = 20f / 255f, blue = 27f / 255f, alpha = 0.90f)

    /** Episode drawer; a shade heavier than the rail because it covers more. */
    val DrawerFill = Color(red = 18f / 255f, green = 20f / 255f, blue = 27f / 255f, alpha = 0.92f)

    // A selected chip is tinted rather than filled, so the video stays readable
    // behind it. The label lifts to a light blue instead of white.
    val ChipActiveFill = Color(red = 10f / 255f, green = 132f / 255f, blue = 255f / 255f, alpha = 0.16f)
    val ChipActiveBorder = Color(red = 10f / 255f, green = 132f / 255f, blue = 255f / 255f, alpha = 0.55f)
    val ChipActiveLabel = Color(0xFF7EC0FF)

    /** Engine strings: mpv messages, track ids, cache figures. */
    val DiagnosticText = Color(0xFF6F7789)

    /** Endpoint labels under a slider's scale. */
    val TickLabel = Color(0xFF565E70)

    /** Track of a switch in its off position. */
    val SwitchOff = Color(0xFF424753)
}

object HaloSpacing {
    val Xs = 4.dp
    val Sm = 8.dp
    val Md = 16.dp
    val Lg = 24.dp
    val Xl = 32.dp
}

object HaloRadius {
    val Sm = 8.dp
    val Md = 12.dp
    val Lg = 16.dp
    val Xl = 20.dp
    val Pill = 999.dp
}

/** The text styles of one palette, built once per palette rather than on every read. */
@Immutable
internal class HaloTypeStyles(text: Color, textDim: Color) {
    val largeTitle = TextStyle(
        color = text,
        fontSize = 30.sp,
        fontWeight = FontWeight.ExtraBold,
        letterSpacing = (-0.6).sp,
    )
    val title = TextStyle(
        color = text,
        fontSize = 24.sp,
        fontWeight = FontWeight.ExtraBold,
        letterSpacing = 0.2.sp,
    )
    val heading = TextStyle(
        color = text,
        fontSize = 18.sp,
        fontWeight = FontWeight.Bold,
        letterSpacing = (-0.3).sp,
    )
    val body = TextStyle(color = text, fontSize = 14.sp, lineHeight = 20.sp)
    val callout = TextStyle(color = text, fontSize = 15.sp, fontWeight = FontWeight.SemiBold)
    val caption = TextStyle(color = textDim, fontSize = 12.5.sp)
    val overline = TextStyle(
        color = textDim,
        fontSize = 12.sp,
        fontWeight = FontWeight.SemiBold,
        letterSpacing = 0.5.sp,
    )
}

/** The app's text styles, coloured for the palette of the nearest [HaloTheme]. */
object HaloType {
    val LargeTitle: TextStyle @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.type.largeTitle
    val Title: TextStyle @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.type.title
    val Heading: TextStyle @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.type.heading
    val Body: TextStyle @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.type.body
    val Callout: TextStyle @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.type.callout
    val Caption: TextStyle @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.type.caption
    val Overline: TextStyle @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.type.overline
    const val OverlineUppercase = true
}

object HaloDimensions {
    val PosterWidth = 112.dp
    val PosterHeight = 168.dp
    const val PosterRatio = 1.5f
    val TabBarSpace = 96.dp
    val LoginMaxWidth = 480.dp
}

/** The title page's hero wash in the palette of the nearest [HaloTheme]; stops at [HaloHeroScrimLocations]. */
val HaloHeroScrim: List<Color> @Composable @ReadOnlyComposable get() = LocalHaloPalette.current.heroScrim
val HaloHeroScrimLocations = listOf(0f, 0.4f, 0.82f, 1f)

private val DarkColorScheme = darkColorScheme(
    primary = HaloPalette.Dark.accent,
    onPrimary = HaloPalette.Dark.onAccent,
    background = HaloPalette.Dark.background,
    onBackground = HaloPalette.Dark.text,
    surface = HaloPalette.Dark.surface,
    onSurface = HaloPalette.Dark.text,
    surfaceVariant = HaloPalette.Dark.surfaceHigh,
    outline = HaloPalette.Dark.border,
    error = HaloPalette.Dark.danger,
)

private val LightColorScheme = lightColorScheme(
    primary = HaloPalette.Light.accent,
    onPrimary = HaloPalette.Light.onAccent,
    background = HaloPalette.Light.background,
    onBackground = HaloPalette.Light.text,
    surface = HaloPalette.Light.surface,
    onSurface = HaloPalette.Light.text,
    surfaceVariant = HaloPalette.Light.surfaceHigh,
    outline = HaloPalette.Light.border,
    error = HaloPalette.Light.danger,
)

/**
 * Draws [content] in [scheme]. Nest a second one to hold a part of the app in
 * one scheme whatever the rest uses, as the player does with [HaloScheme.Dark].
 */
@Composable
fun HaloTheme(scheme: HaloScheme = HaloScheme.Dark, content: @Composable () -> Unit) {
    val palette = HaloPalette.of(scheme)
    CompositionLocalProvider(LocalHaloPalette provides palette) {
        MaterialTheme(
            colorScheme = if (palette.isDark) DarkColorScheme else LightColorScheme,
            content = content,
        )
    }
}
