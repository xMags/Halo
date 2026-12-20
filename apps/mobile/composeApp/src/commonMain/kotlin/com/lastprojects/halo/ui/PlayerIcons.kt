package com.lastprojects.halo.ui

import androidx.compose.ui.graphics.vector.ImageVector

// Generated from the desktop app's icons (apps/desktop/ui/icons), so both
// apps draw the same glyphs: each path is the SVG's own, unchanged.

/**
 * The player's icons, the desktop player's stroked set; [PlayerIcons.LockOpen]
 * and [PlayerIcons.PictureInPicture] are drawn for Android in the same style,
 * as the desktop has neither.
 */
object PlayerIcons {
    /** Desktop player set: `play`. */
    val Play: ImageVector by lazy {
        glyph(
            12f,
            fill("M2 1 11 6 2 11Z"),
        )
    }

    /** Desktop player set: `pause`. */
    val Pause: ImageVector by lazy {
        glyph(
            16f,
            fill("M5 3.4H5.8A1 1 0 0 1 6.8 4.4V11.6A1 1 0 0 1 5.8 12.6H5A1 1 0 0 1 4 11.6V4.4A1 1 0 0 1 5 3.4Z"),
            fill("M10.2 3.4H11A1 1 0 0 1 12 4.4V11.6A1 1 0 0 1 11 12.6H10.2A1 1 0 0 1 9.2 11.6V4.4A1 1 0 0 1 10.2 " +
                "3.4Z"),
        )
    }

    /** Desktop player set: `x`. */
    val Close: ImageVector by lazy {
        glyph(
            16f,
            stroke("M4 4l8 8M12 4l-8 8", width = 1.3f),
        )
    }

    /** The chosen track or option. Desktop player set: `check`. */
    val Check: ImageVector by lazy {
        glyph(
            16f,
            stroke("M3.2 8.4l3 3 6.6-7", width = 1.4f),
        )
    }

    /** Desktop player set: `chevronDown`. */
    val ChevronDown: ImageVector by lazy {
        glyph(
            16f,
            stroke("M3.5 6l4.5 4.5L12.5 6", width = 1.2f),
        )
    }

    /** Desktop player set: `chevronLeft`. */
    val ChevronLeft: ImageVector by lazy {
        glyph(
            16f,
            stroke("M10 3 5 8l5 5", width = 1.2f),
        )
    }

    /** Skips back; the amount is written beside it. Desktop player set: `replay10`. */
    val Replay: ImageVector by lazy {
        glyph(
            16f,
            stroke("M13.5 8A5.5 5.5 0 1 1 11.8 4M11.6 1.4V4.2H8.8", width = 1.2f),
        )
    }

    /** Skips forward; the amount is written beside it. Desktop player set: `forward10`. */
    val Forward: ImageVector by lazy {
        glyph(
            16f,
            stroke("M2.5 8A5.5 5.5 0 1 0 4.2 4M4.4 1.4V4.2H7.2", width = 1.2f),
        )
    }

    /** The whole picture, letterboxed. Desktop player set: `fitContain`. */
    val FitContain: ImageVector by lazy {
        glyph(
            16f,
            stroke("M1.5 3h13v10h-13z", width = 1.2f, alpha = 0.5f),
            stroke("M4.5 5.5h7v5h-7z", width = 1.2f),
        )
    }

    /** The picture cropped to fill the screen. Desktop player set: `fitFill`. */
    val FitFill: ImageVector by lazy {
        glyph(
            16f,
            stroke("M1.5 3h13v10h-13z", width = 1.2f, alpha = 0.5f),
            stroke("M4.5 1h7v14h-7z", width = 1.2f),
        )
    }

    /** Desktop player set: `lock`. */
    val Lock: ImageVector by lazy {
        glyph(
            16f,
            stroke("M4.6 7H11.4A1.2 1.2 0 0 1 12.6 8.2V12.2A1.2 1.2 0 0 1 11.4 13.4H4.6A1.2 1.2 0 0 1 3.4 12.2V8.2A1" +
                ".2 1.2 0 0 1 4.6 7Z", width = 1.1f),
            stroke("M5.6 7V5.2a2.4 2.4 0 0 1 4.8 0V7", width = 1.1f),
        )
    }

    /** The desktop has no unlock icon. Drawn for Android in the player set's style. */
    val LockOpen: ImageVector by lazy {
        glyph(
            16f,
            stroke("M4.6 7H11.4A1.2 1.2 0 0 1 12.6 8.2V12.2A1.2 1.2 0 0 1 11.4 13.4H4.6A1.2 1.2 0 0 1 3.4 12.2V8.2A1" +
                ".2 1.2 0 0 1 4.6 7Z", width = 1.1f),
            stroke("M5.6 7V5.2a2.4 2.4 0 0 1 4.6-.9", width = 1.1f),
        )
    }

    /** The desktop has no picture-in-picture icon. Drawn for Android in the player set's style. */
    val PictureInPicture: ImageVector by lazy {
        glyph(
            16f,
            stroke("M3.2 3H12.8A1.4 1.4 0 0 1 14.2 4.4V11.6A1.4 1.4 0 0 1 12.8 13H3.2A1.4 1.4 0 0 1 1.8 11.6V4.4A1.4" +
                " 1.4 0 0 1 3.2 3Z", width = 1.1f),
            fill("M8.8 8H11.8A0.6 0.6 0 0 1 12.4 8.6V10.6A0.6 0.6 0 0 1 11.8 11.2H8.8A0.6 0.6 0 0 1 8.2 10.6V8.6A0" +
                ".6 0.6 0 0 1 8.8 8Z"),
            stroke("M8.8 8H11.8A0.6 0.6 0 0 1 12.4 8.6V10.6A0.6 0.6 0 0 1 11.8 11.2H8.8A0.6 0.6 0 0 1 8.2 10.6V8.6A0" +
                ".6 0.6 0 0 1 8.8 8Z", width = 1.1f),
        )
    }

    /** Desktop player set: `sun`. */
    val Brightness: ImageVector by lazy {
        glyph(
            16f,
            stroke("M4.9 8A3.1 3.1 0 1 0 11.1 8A3.1 3.1 0 1 0 4.9 8Z", width = 1.1f),
            stroke("M8 1.4v1.7M8 12.9v1.7M1.4 8h1.7M12.9 8h1.7M3.6 3.6l1.2 1.2M11.2 11.2l1.2 1.2M12.4 3.6l-1.2 1.2M4" +
                ".8 11.2l-1.2 1.2", width = 1.1f),
        )
    }

    /** Desktop player set: `volume`. */
    val Volume: ImageVector by lazy {
        glyph(
            16f,
            stroke("M3 6h2.4L9 3v10L5.4 10H3zM11.4 5.6a3.4 3.4 0 0 1 0 4.8", width = 1.2f),
        )
    }

    /** Playback speed, and the server's latency. Desktop player set: `speed`. */
    val Speed: ImageVector by lazy {
        glyph(
            16f,
            stroke("M3 12.2a5.6 5.6 0 1 1 10 0", width = 1.2f),
            stroke("M8 9.4l2.8-2.8", width = 1.2f),
        )
    }
}
