package com.lastprojects.halo.screens

import androidx.compose.ui.Modifier
import androidx.compose.ui.layout.layout
import androidx.compose.ui.unit.Dp

/**
 * Lays out one item of a vertical list across the list's full width, out past
 * its horizontal content padding of [side] on each edge.
 *
 * For a header above a centred reading column: the rows keep to the column
 * while the header starts at the screen's own margin, like the tabs' headers.
 * The item reports a width wider than it was offered and the list centres it,
 * which works because the padding is the same on both edges. Its bounds really
 * are that wide, so a back button at its leading edge still takes taps; the
 * list itself has to span the content area for that, not just the column.
 */
internal fun Modifier.spanListPadding(side: Dp): Modifier = layout { measurable, constraints ->
    // Exactly the list's width: a list offers its rows a minimum of zero, and
    // anything narrower would be centred short of both edges.
    val wider = if (constraints.hasBoundedWidth) {
        val width = constraints.maxWidth + side.roundToPx() * 2
        constraints.copy(minWidth = width, maxWidth = width)
    } else {
        constraints
    }
    val placeable = measurable.measure(wider)
    layout(placeable.width, placeable.height) { placeable.place(0, 0) }
}
