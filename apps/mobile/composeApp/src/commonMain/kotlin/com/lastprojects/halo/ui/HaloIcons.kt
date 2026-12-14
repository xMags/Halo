package com.lastprojects.halo.ui

import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.graphics.vector.PathParser
import androidx.compose.ui.unit.dp

/**
 * The app's icons, held as the raw 24dp path data from Google's Material Icons
 * (Apache-2.0) rather than taken as a dependency. The published icon artifacts
 * are either the ~2000-icon extended set or a Compose Multiplatform build that
 * stopped several versions behind the one this app uses; a handful of glyphs
 * does not justify either.
 *
 * The strings are the source files' path data verbatim, handed to Compose's own
 * [PathParser] — nothing is transcribed into the vector-builder DSL by hand, so
 * there is no step where a glyph can be silently mangled. Each source file also
 * carries a full-bounds rectangle ("M0 0h24v24H0z") as a `fill="none"` spacer;
 * those are dropped, since an ImageVector would paint them as a solid tile.
 *
 * Fill is opaque white only because it must be something: `Icon` replaces it
 * with its own tint.
 */
object HaloIcons {
    val Search: ImageVector by lazy {
        icon(
            "M15.5 14h-.79l-.28-.27C15.41 12.59 16 11.11 16 9.5 16 5.91 13.09 3 9.5 3S3 5.91 3 " +
                "9.5 5.91 16 9.5 16c1.61 0 3.09-.59 4.23-1.57l.27.28v.79l5 4.99L20.49 19l-4.99-5zm-6 " +
                "0C7.01 14 5 11.99 5 9.5S7.01 5 9.5 5 14 7.01 14 9.5 11.99 14 9.5 14z",
        )
    }

    /** Filled circle-with-cross; clears a populated field. */
    val CloseCircle: ImageVector by lazy {
        icon(
            "M12 2C6.47 2 2 6.47 2 12s4.47 10 10 10 10-4.47 10-10S17.53 2 12 2zm5 13.59L15.59 17 " +
                "12 13.41 8.41 17 7 15.59 10.59 12 7 8.41 8.41 7 12 10.59 15.59 7 17 8.41 13.41 12 " +
                "17 15.59z",
        )
    }

    val Close: ImageVector by lazy {
        icon(
            "M19 6.41L17.59 5 12 10.59 6.41 5 5 6.41 10.59 12 5 17.59 6.41 19 12 13.41 17.59 19 " +
                "19 17.59 13.41 12z",
        )
    }

    val Check: ImageVector by lazy {
        icon("M9 16.17L4.83 12l-1.42 1.41L9 19 21 7l-1.41-1.41z")
    }

    /** Marks a watched episode. Upstream draws the disc and the tick as one path. */
    val CheckCircle: ImageVector by lazy {
        icon(
            "M12 2C6.48 2 2 6.48 2 12s4.48 10 10 10 10-4.48 10-10S17.52 2 12 2zm-2 15-5-5 1.41-1.41L10 " +
                "14.17l7.59-7.59L19 8l-9 9z",
        )
    }

    /** Opens a picker (the season chip); the back affordance points the other way. */
    val ChevronDown: ImageVector by lazy {
        icon("M16.59 8.59L12 13.17 7.41 8.59 6 10l6 6 6-6z")
    }

    val ChevronLeft: ImageVector by lazy {
        icon("M15.41 7.41L14 6l-6 6 6 6 1.41-1.41L10.83 12z")
    }

    val Play: ImageVector by lazy { icon("M8 5v14l11-7z") }

    /** Copies a source's file name. */
    val Copy: ImageVector by lazy {
        icon(
            "M16 1H4c-1.1 0-2 .9-2 2v14h2V3h12V1zm3 4H8c-1.1 0-2 .9-2 2v14c0 1.1.9 2 2 2h11c1.1 0 " +
                "2-.9 2-2V7c0-1.1-.9-2-2-2zm0 16H8V7h11v14z",
        )
    }

    /** The account avatar without a picture or an account (Material "person"). */
    val Person: ImageVector by lazy {
        icon("M12 12c2.21 0 4-1.79 4-4s-1.79-4-4-4-4 1.79-4 4 1.79 4 4 4zm0 2c-2.67 0-8 1.34-8 4v2h16v-2c0-2.66-5.33-4-8-4z")
    }

    /** Opens a list's sort order (Material "swap_vert"). */
    val Sort: ImageVector by lazy {
        icon("M16 17.01V10h-2v7.01h-3L15 21l4-3.99h-3zM9 3L5 6.99h3V14h2V6.99h3L9 3z")
    }

    /** An addon: the puzzle piece. */
    val Extension: ImageVector by lazy {
        icon(
            "M20.5 11H19V7c0-1.1-.9-2-2-2h-4V3.5C13 2.12 11.88 1 10.5 1S8 2.12 8 3.5V5H4c-1.1 0-1.99.9-1.99 " +
                "2v3.8H3.5c1.49 0 2.7 1.21 2.7 2.7s-1.21 2.7-2.7 2.7H2V20c0 1.1.9 2 2 2h3.8v-1.5c0-1.49 " +
                "1.21-2.7 2.7-2.7 1.49 0 2.7 1.21 2.7 2.7V22H17c1.1 0 2-.9 2-2v-4h1.5c1.38 0 2.5-1.12 " +
                "2.5-2.5S21.88 11 20.5 11z",
        )
    }

    val Subtitles: ImageVector by lazy {
        icon(
            "M20 4H4c-1.1 0-2 .9-2 2v12c0 1.1.9 2 2 2h16c1.1 0 2-.9 2-2V6c0-1.1-.9-2-2-2zM4 12h4v2H4v-2zm10 " +
                "6H4v-2h10v2zm6 0h-4v-2h4v2zm0-4H10v-2h10v2z",
        )
    }

    /** An action that continues in the browser. */
    val OpenInNew: ImageVector by lazy {
        icon(
            "M19 19H5V5h7V3H5c-1.11 0-2 .9-2 2v14c0 1.1.89 2 2 2h14c1.1 0 2-.9 2-2v-7h-2v7zM14 " +
                "3v2h3.59l-9.83 9.83 1.41 1.41L19 6.41V10h2V3h-7z",
        )
    }

    // --- Player chrome ---------------------------------------------------
    // Upstream names, where they differ from the property: PictureInPicture is
    // "picture_in_picture_alt", Brightness is "brightness_5".

    val Pause: ImageVector by lazy { icon("M6 19h4V5H6v14zm8-14v14h4V5h-4z") }

    val PictureInPicture: ImageVector by lazy {
        icon(
            "M19 11h-8v6h8v-6zm4 8V4.98C23 3.88 22.1 3 21 3H3c-1.1 0-2 .88-2 1.98V19c0 1.1.9 2 2 " +
                "2h18c1.1 0 2-.9 2-2zm-2 .02H3V4.97h18v14.05z",
        )
    }

    /** Toggles the fit mode between contain and cover. */
    val FitScreen: ImageVector by lazy {
        icon(
            "M17 4h3c1.1 0 2 .9 2 2v2h-2V6h-3V4zM4 8V6h3V4H4c-1.1 0-2 .9-2 2v2h2zm16 8v2h-3v2h3c1.1 " +
                "0 2-.9 2-2v-2h-2zM7 18H4v-2H2v2c0 1.1.9 2 2 2h3v-2zM18 8H6v8h12V8z",
        )
    }

    val LockOpen: ImageVector by lazy {
        icon(
            "M12 17c1.1 0 2-.9 2-2s-.9-2-2-2-2 .9-2 2 .9 2 2 2zm6-9h-1V6c0-2.76-2.24-5-5-5S7 3.24 7 " +
                "6h1.9c0-1.71 1.39-3.1 3.1-3.1 1.71 0 3.1 1.39 3.1 3.1v2H6c-1.1 0-2 .9-2 2v10c0 1.1.9 " +
                "2 2 2h12c1.1 0 2-.9 2-2V10c0-1.1-.9-2-2-2zm0 12H6V10h12v10z",
        )
    }

    val Lock: ImageVector by lazy {
        icon(
            "M18 8h-1V6c0-2.76-2.24-5-5-5S7 3.24 7 6v2H6c-1.1 0-2 .9-2 2v10c0 1.1.9 2 2 2h12c1.1 0 " +
                "2-.9 2-2V10c0-1.1-.9-2-2-2zm-6 9c-1.1 0-2-.9-2-2s.9-2 2-2 2 .9 2 2-.9 2-2 2zm3.1-9H8.9V6c0" +
                "-1.71 1.39-3.1 3.1-3.1 1.71 0 3.1 1.39 3.1 3.1v2z",
        )
    }

    /** Labels the brightness half of the vertical drag gesture HUD. */
    val Brightness: ImageVector by lazy {
        icon(
            "M20 15.31L23.31 12 20 8.69V4h-4.69L12 .69 8.69 4H4v4.69L.69 12 4 15.31V20h4.69L12 " +
                "23.31 15.31 20H20v-4.69zM12 18c-3.31 0-6-2.69-6-6s2.69-6 6-6 6 2.69 6 6-2.69 6-6 6z",
        )
    }

    val VolumeUp: ImageVector by lazy {
        icon(
            "M3 9v6h4l5 5V4L7 9H3zm13.5 3c0-1.77-1.02-3.29-2.5-4.03v8.05c1.48-.73 2.5-2.25 2.5-4.02zM14 " +
                "3.23v2.06c2.89.86 5 3.54 5 6.71s-2.11 5.85-5 6.71v2.06c4.01-.91 7-4.49 7-8.77s-2.99-7.86" +
                "-7-8.77z",
        )
    }

    // The two skip glyphs ship as three separate paths upstream (the arc, then
    // the "1" and the "0"), so they are passed through as three rather than
    // spliced into one string.
    val Replay10: ImageVector by lazy {
        icon(
            "M11.99,5V1l-5,5l5,5V7c3.31,0,6,2.69,6,6s-2.69,6-6,6s-6-2.69-6-6h-2c0,4.42,3.58,8,8,8s8" +
                "-3.58,8-8S16.41,5,11.99,5z",
            "M10.89,16h-0.85v-3.26l-1.01,0.31v-0.69l1.77-0.63h0.09V16z",
            "M15.17,14.24c0,0.32-0.03,0.6-0.1,0.82s-0.17,0.42-0.29,0.57s-0.28,0.26-0.45,0.33s-0.37,0.1" +
                "-0.59,0.1 s-0.41-0.03-0.59-0.1s-0.33-0.18-0.46-0.33s-0.23-0.34-0.3-0.57s-0.11-0.5-0.11-0.82" +
                "V13.5c0-0.32,0.03-0.6,0.1-0.82 s0.17-0.42,0.29-0.57s0.28-0.26,0.45-0.33s0.37-0.1,0.59-0.1s" +
                "0.41,0.03,0.59,0.1c0.18,0.07,0.33,0.18,0.46,0.33 s0.23,0.34,0.3,0.57s0.11,0.5,0.11,0.82" +
                "V14.24z M14.32,13.38c0-0.19-0.01-0.35-0.04-0.48s-0.07-0.23-0.12-0.31 s-0.11-0.14-0.19-0.17s" +
                "-0.16-0.05-0.25-0.05s-0.18,0.02-0.25,0.05s-0.14,0.09-0.19,0.17s-0.09,0.18-0.12,0.31 s-0.04," +
                "0.29-0.04,0.48v0.97c0,0.19,0.01,0.35,0.04,0.48s0.07,0.24,0.12,0.32s0.11,0.14,0.19,0.17s0.16," +
                "0.05,0.25,0.05 s0.18-0.02,0.25-0.05s0.14-0.09,0.19-0.17s0.09-0.19,0.11-0.32s0.04-0.29,0.04" +
                "-0.48V13.38z",
        )
    }

    val Forward10: ImageVector by lazy {
        icon(
            "M18,13c0,3.31-2.69,6-6,6s-6-2.69-6-6s2.69-6,6-6v4l5-5l-5-5v4c-4.42,0-8,3.58-8,8c0,4.42," +
                "3.58,8,8,8s8-3.58,8-8H18z",
            // Upstream draws the "1" as <polygon points="…">; the points are
            // transcribed unchanged as a closed moveto/lineto run.
            "M10.86,15.94L10.86,11.67L10.77,11.67L9,12.3L9,12.99L10.01,12.68L10.01,15.94z",
            "M12.25,13.44v0.74c0,1.9,1.31,1.82,1.44,1.82c0.14,0,1.44,0.09,1.44-1.82v-0.74c0-1.9-1.31" +
                "-1.82-1.44-1.82 C13.55,11.62,12.25,11.53,12.25,13.44z M14.29,13.32v0.97c0,0.77-0.21,1.03" +
                "-0.59,1.03c-0.38,0-0.6-0.26-0.6-1.03v-0.97 c0-0.75,0.22-1.01,0.59-1.01C14.07,12.3,14.29," +
                "12.57,14.29,13.32z",
        )
    }

    /** [Replay10]'s arrow without its digits, for a skip of any other length. */
    val ReplayStep: ImageVector by lazy {
        icon(
            "M11.99,5V1l-5,5l5,5V7c3.31,0,6,2.69,6,6s-2.69,6-6,6s-6-2.69-6-6h-2c0,4.42,3.58,8,8,8s8" +
                "-3.58,8-8S16.41,5,11.99,5z",
        )
    }

    /** [Forward10]'s arrow without its digits, for a skip of any other length. */
    val ForwardStep: ImageVector by lazy {
        icon(
            "M18,13c0,3.31-2.69,6-6,6s-6-2.69-6-6s2.69-6,6-6v4l5-5l-5-5v4c-4.42,0-8,3.58-8,8c0,4.42," +
                "3.58,8,8,8s8-3.58,8-8H18z",
        )
    }

    /**
     * Opens the episode drawer. Upstream declares `fill-rule="evenodd"`; the
     * four cut-outs are wound opposite to their tiles, so the default nonzero
     * rule punches the same holes.
     */
    val GridView: ImageVector by lazy {
        icon(
            "M3 3v8h8V3H3zm6 6H5V5h4v4zm-6 4v8h8v-8H3zm6 6H5v-4h4v4zm4-16v8h8V3h-8zm6 6h-4V5h4v4zm-6 " +
                "4v8h8v-8h-8zm6 6h-4v-4h4v4z",
        )
    }

    /** Marks a past search term. Upstream ships the dial and the hands as two paths. */
    val Clock: ImageVector by lazy {
        icon(
            "M11.99 2C6.47 2 2 6.48 2 12s4.47 10 9.99 10C17.52 22 22 17.52 22 12S17.52 2 11.99 2zM12 " +
                "20c-4.42 0-8-3.58-8-8s3.58-8 8-8 8 3.58 8 8-3.58 8-8 8z" +
                "M12.5 7H11v6l5.25 3.15.75-1.23-4.5-2.67z",
        )
    }

    val Star: ImageVector by lazy {
        icon("M12 17.27 18.18 21l-1.64-7.03L22 9.24l-7.19-.61L12 2 9.19 8.63 2 9.24l5.46 4.73L5.82 21z")
    }

    // Tab glyphs come in pairs: the outline marks an unselected tab, the solid
    // fill the selected one. Bookmark's outline is a separate upstream icon
    // ("bookmark_border") — its own outlined variant is the same solid shape.
    val Home: ImageVector by lazy { icon("M10 20v-6h4v6h5v-8h3L12 3 2 12h3v8z") }

    val HomeOutline: ImageVector by lazy {
        icon("M12 5.69l5 4.5V18h-2v-6H9v6H7v-7.81l5-4.5M12 3L2 12h3v8h6v-6h2v6h6v-8h3L12 3z")
    }

    val Bookmark: ImageVector by lazy {
        icon("M17 3H7c-1.1 0-1.99.9-1.99 2L5 21l7-3 7 3V5c0-1.1-.9-2-2-2z")
    }

    val BookmarkOutline: ImageVector by lazy {
        icon("M17 3H7c-1.1 0-1.99.9-1.99 2L5 21l7-3 7 3V5c0-1.1-.9-2-2-2zm0 15l-5-2.18L7 18V5h10v13z")
    }

    val Download: ImageVector by lazy {
        icon("M5,20h14v-2H5V20z M19,9h-4V3H9v6H5l7,7L19,9z")
    }

    val DownloadOutline: ImageVector by lazy {
        icon("M19 9h-4V3H9v6H5l7 7 7-7zm-8 2V5h2v6h1.17L12 13.17 9.83 11H11zm-6 7h14v2H5z")
    }

    val Trash: ImageVector by lazy {
        icon(
            "M6 19c0 1.1.9 2 2 2h8c1.1 0 2-.9 2-2V7H6v12zM19 4h-3.5l-1-1h-5l-1 1H5v2h14V4z",
        )
    }

    /** Material `info` (outlined): a title menu's "Open details". */
    val Info: ImageVector by lazy {
        icon(
            "M11 7h2v2h-2zm0 4h2v6h-2zm1-9C6.48 2 2 6.48 2 12s4.48 10 10 10 10-4.48 10-10S17.52 2 12 2z" +
                "m0 18c-4.41 0-8-3.59-8-8s3.59-8 8-8 8 3.59 8 8-3.59 8-8 8z",
        )
    }

    /** Material `undo`: "Mark as unwatched". */
    val Undo: ImageVector by lazy {
        icon(
            "M12.5 8c-2.65 0-5.05.99-6.9 2.6L2 7v9h9l-3.62-3.62c1.39-1.16 3.16-1.88 5.12-1.88 " +
                "3.54 0 6.55 2.31 7.6 5.5l2.37-.78C21.08 11.03 17.15 8 12.5 8z",
        )
    }

    /** Material `done_all`: "Mark earlier episodes as watched". */
    val DoneAll: ImageVector by lazy {
        icon(
            "M18 7l-1.41-1.41-6.34 6.34 1.41 1.41L18 7zm4.24-1.41L11.66 16.17 7.48 12l-1.41 1.41L11.66 19" +
                "l12-12-1.42-1.41zM.41 13.41L6 19l1.41-1.41L1.83 12 .41 13.41z",
        )
    }

    val Refresh: ImageVector by lazy {
        icon(
            "M17.65 6.35C16.2 4.9 14.21 4 12 4c-4.42 0-7.99 3.58-8 8s3.58 8 8 8c3.73 0 6.84-2.55 " +
                "7.73-6h-2.08c-.82 2.33-3.04 4-5.65 4-3.31 0-6-2.69-6-6s2.69-6 6-6c1.66 0 3.14.69 " +
                "4.22 1.78L13 11h7V4l-2.35 2.35z",
        )
    }

    val Settings: ImageVector by lazy {
        icon(
            "M19.14,12.94c0.04-0.3,0.06-0.61,0.06-0.94c0-0.32-0.02-0.64-0.07-0.94l2.03-1.58c0.18-0.14," +
                "0.23-0.41,0.12-0.61l-1.92-3.32c-0.12-0.22-0.37-0.29-0.59-0.22l-2.39,0.96c-0.5-0.38-1.03-0.7," +
                "-1.62-0.94L14.4,2.81c-0.04-0.24-0.24-0.41-0.48-0.41h-3.84c-0.24,0-0.43,0.17-0.47,0.41L9.25," +
                "5.35C8.66,5.59,8.12,5.92,7.63,6.29L5.24,5.33c-0.22-0.08-0.47,0-0.59,0.22L2.74,8.87C2.62,9.08," +
                "2.66,9.34,2.86,9.48l2.03,1.58C4.84,11.36,4.8,11.69,4.8,12s0.02,0.64,0.07,0.94l-2.03,1.58c-0.18," +
                "0.14-0.23,0.41-0.12,0.61l1.92,3.32c0.12,0.22,0.37,0.29,0.59,0.22l2.39-0.96c0.5,0.38,1.03,0.7," +
                "1.62,0.94l0.36,2.54c0.05,0.24,0.24,0.41,0.48,0.41h3.84c0.24,0,0.44-0.17,0.47-0.41l0.36-2.54c0.59," +
                "-0.24,1.13-0.56,1.62-0.94l2.39,0.96c0.22,0.08,0.47,0,0.59-0.22l1.92-3.32c0.12-0.22,0.07-0.47," +
                "-0.12-0.61L19.14,12.94z M12,15.6c-1.98,0-3.6-1.62-3.6-3.6s1.62-3.6,3.6-3.6s3.6,1.62,3.6,3.6" +
                "S13.98,15.6,12,15.6z",
        )
    }

    val SettingsOutline: ImageVector by lazy {
        icon(
            "M19.43 12.98c.04-.32.07-.64.07-.98 0-.34-.03-.66-.07-.98l2.11-1.65c.19-.15.24-.42.12-.64l-2-3.46" +
                "c-.09-.16-.26-.25-.44-.25-.06 0-.12.01-.17.03l-2.49 1c-.52-.4-1.08-.73-1.69-.98l-.38-2.65" +
                "C14.46 2.18 14.25 2 14 2h-4c-.25 0-.46.18-.49.42l-.38 2.65c-.61.25-1.17.59-1.69.98l-2.49-1" +
                "c-.06-.02-.12-.03-.18-.03-.17 0-.34.09-.43.25l-2 3.46c-.13.22-.07.49.12.64l2.11 1.65c-.04.32" +
                "-.07.65-.07.98 0 .33.03.66.07.98l-2.11 1.65c-.19.15-.24.42-.12.64l2 3.46c.09.16.26.25.44.25.06 0 " +
                ".12-.01.17-.03l2.49-1c.52.4 1.08.73 1.69.98l.38 2.65c.03.24.24.42.49.42h4c.25 0 .46-.18.49-.42l.38" +
                "-2.65c.61-.25 1.17-.59 1.69-.98l2.49 1c.06.02.12.03.18.03.17 0 .34-.09.43-.25l2-3.46c.12-.22.07" +
                "-.49-.12-.64l-2.11-1.65zm-1.98-1.71c.04.31.05.52.05.73 0 .21-.02.43-.05.73l-.14 1.13.89.7 1.08.84" +
                "-.7 1.21-1.27-.51-1.04-.42-.9.68c-.43.32-.84.56-1.25.73l-1.06.43-.16 1.13-.2 1.35h-1.4l-.19-1.35" +
                "-.16-1.13-1.06-.43c-.43-.18-.83-.41-1.23-.71l-.91-.7-1.06.43-1.27.51-.7-1.21 1.08-.84.89-.7-.14" +
                "-1.13c-.03-.31-.05-.54-.05-.74s.02-.43.05-.73l.14-1.13-.89-.7-1.08-.84.7-1.21 1.27.51 1.04.42.9" +
                "-.68c.43-.32.84-.56 1.25-.73l1.06-.43.16-1.13.2-1.35h1.39l.19 1.35.16 1.13 1.06.43c.43.18.83.41 " +
                "1.23.71l.91.7 1.06-.43 1.27-.51.7 1.21-1.07.85-.89.7.14 1.13zM12 8c-2.21 0-4 1.79-4 4s1.79 4 4 " +
                "4 4-1.79 4-4-1.79-4-4-4zm0 6c-1.1 0-2-.9-2-2s.9-2 2-2 2 .9 2 2-.9 2-2 2z",
        )
    }

    /** A web link (Material "link"). */
    val Link: ImageVector by lazy {
        icon(
            "M3.9 12c0-1.71 1.39-3.1 3.1-3.1h4V7H7c-2.76 0-5 2.24-5 5s2.24 5 5 5h4v-1.9H7c-1.71 0-3.1-1.39-3.1-3.1zM8 " +
                "13h8v-2H8v2zm9-6h-4v1.9h4c1.71 0 3.1 1.39 3.1 3.1s-1.39 3.1-3.1 3.1h-4V17h4c2.76 0 5-2.24 5-5s-2.24-5-5-5z",
        )
    }

    /** Films and series (Material "movie"). */
    val Movie: ImageVector by lazy {
        icon("M18 4l2 4h-3l-2-4h-2l2 4h-3l-2-4H8l2 4H7L5 4H4c-1.1 0-1.99.9-1.99 2L2 18c0 1.1.9 2 2 2h16c1.1 0 2-.9 2-2V4h-4z")
    }

    /** A series (Material "tv"). */
    val Tv: ImageVector by lazy {
        icon("M21 3H3c-1.1 0-2 .9-2 2v12c0 1.1.9 2 2 2h5v2h8v-2h5c1.1 0 1.99-.9 1.99-2L23 5c0-1.1-.9-2-2-2zm0 14H3V5h18v12z")
    }

    /** A kind filter that left nothing (Material "filter_list"). */
    val Filter: ImageVector by lazy {
        icon("M10 18h4v-2h-4v2zM3 6v2h18V6H3zm3 7h12v-2H6v2z")
    }

    /** Nothing could be reached (Material "cloud_off"). */
    val CloudOff: ImageVector by lazy {
        icon(
            "M19.35 10.04C18.67 6.59 15.64 4 12 4c-1.48 0-2.85.43-4.01 1.17l1.46 1.46C10.21 6.23 11.08 6 12 6c3.04 0 " +
                "5.5 2.46 5.5 5.5v.5H19c1.66 0 3 1.34 3 3 0 1.13-.64 2.11-1.56 2.62l1.45 1.45C23.16 18.16 24 16.68 24 " +
                "15c0-2.64-2.05-4.78-4.65-4.96zM3 5.27l2.75 2.74C2.56 8.15 0 10.77 0 14c0 3.31 2.69 6 6 6h11.73l2 2L21 " +
                "20.73 4.27 4 3 5.27zM7.73 10l8 8H6c-2.21 0-4-1.79-4-4s1.79-4 4-4h1.73z",
        )
    }

    /** An IMDb or TVDB id: a card with a portrait and two lines, drawn as strokes. */
    val IdCard: ImageVector by lazy {
        strokedIcon("M4 5.5h16a1.5 1.5 0 0 1 1.5 1.5v10a1.5 1.5 0 0 1-1.5 1.5H4A1.5 1.5 0 0 1 2.5 17V7A1.5 1.5 0 0 1 4 5.5z", "M6 9.5h4v5H6z", "M13 10h5", "M13 14h4")
    }

    /** A magnet link: a horseshoe magnet, drawn as strokes, as the desktop draws it. */
    val Magnet: ImageVector by lazy {
        strokedIcon("M6,4 H10 V12 A2,2 0 0 0 14,12 V4 H18 V12 A6,6 0 0 1 6,12 Z", "M6,8 H10", "M14,8 H18")
    }
}

/**
 * Several sources draw a glyph as more than one `<path>`; those are kept apart
 * here rather than spliced into one string, so each stays byte-identical to its
 * source and no two contours can interact through the fill rule.
 */
private fun icon(vararg pathData: String): ImageVector =
    ImageVector.Builder(
        defaultWidth = 24.dp,
        defaultHeight = 24.dp,
        viewportWidth = 24f,
        viewportHeight = 24f,
    ).apply {
        pathData.forEach { data ->
            addPath(
                pathData = PathParser().parsePathString(data).toNodes(),
                fill = SolidColor(Color.White),
            )
        }
    }.build()

/** A glyph drawn as 1.6-unit round strokes rather than filled, for the two drawn here rather than taken from Material. */
private fun strokedIcon(vararg pathData: String): ImageVector =
    ImageVector.Builder(
        defaultWidth = 24.dp,
        defaultHeight = 24.dp,
        viewportWidth = 24f,
        viewportHeight = 24f,
    ).apply {
        pathData.forEach { data ->
            addPath(
                pathData = PathParser().parsePathString(data).toNodes(),
                fill = null,
                stroke = SolidColor(Color.White),
                strokeLineWidth = 1.6f,
                strokeLineCap = StrokeCap.Round,
                strokeLineJoin = StrokeJoin.Round,
            )
        }
    }.build()
