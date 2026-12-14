package com.lastprojects.halo.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.GridItemSpan
import androidx.compose.foundation.lazy.grid.LazyGridState
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.lazy.grid.rememberLazyGridState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.foundation.layout.Arrangement

/**
 * One poster's worth of display data.
 *
 * Catalog metas, library rows, and watch-state rows are three different API
 * shapes that all render as this same card, so the card is typed against this
 * rather than against any one of them; screens map their own data in.
 */
data class PosterItem(
    val key: String,
    val title: String,
    val posterUrl: String? = null,
    /** 0..1 watch progress; null for anything never played. */
    val progress: Float? = null,
    /** A second, dimmer line under the label (a year, a role); shown only with labels. */
    val subtitle: String? = null,
    /**
     * Art that is missing or fails to load shows the title on a muted card
     * instead of a blank one. Search and person pages only, where a title
     * without a poster is common and still worth reading.
     */
    val softPlaceholder: Boolean = false,
    /** A short label in the art's top-left corner: the episode on a Continue watching card. */
    val corner: String? = null,
) {
    /** Stremio's poster for the title, when the key's id is an IMDb one. */
    val fallbackPosterUrl: String? get() = metahubPosterUrl(key.substringAfter(':'))
}

private val ImdbId = Regex("^tt\\d+$")

/**
 * Stremio's own poster for an IMDb title, what a catalog falls back on when an
 * addon's art does not load. Null for any other kind of id, which metahub does
 * not know.
 */
fun metahubPosterUrl(id: String?): String? =
    id?.takeIf { ImdbId.matches(it) }?.let { "https://images.metahub.space/poster/medium/$it/img" }

/** Below this, the progress bar is a sliver that reads as a rendering artifact. */
private const val MinVisibleProgress = 0.02f

private val PosterShape = RoundedCornerShape(HaloRadius.Md)

/**
 * Poster-forward card: art only unless [showLabel] is set.
 *
 * Size comes from the caller's [modifier] — `Modifier.width(...)` inside a row,
 * or nothing at all inside a grid cell, which already arrives at a fixed width.
 * The art holds the poster aspect ratio either way, so a card never has to be
 * told both dimensions.
 */
@Composable
fun PosterCard(
    item: PosterItem,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    showLabel: Boolean = false,
    /** Opens the card's long-press menu; null leaves long presses doing nothing. */
    onLongPress: (() -> Unit)? = null,
) {
    Column(modifier.longPressClickable(onClick = onClick, role = null, onLongPress = onLongPress)) {
        Box(
            Modifier
                .fillMaxWidth()
                .aspectRatio(1f / HaloDimensions.PosterRatio)
                .clip(PosterShape),
        ) {
            HaloAsyncImage(
                url = item.posterUrl,
                fallbackUrl = item.fallbackPosterUrl,
                contentDescription = item.title,
                modifier = Modifier.fillMaxSize(),
                failure = if (item.softPlaceholder) {
                    { SoftPosterPlaceholder(item.title) }
                } else {
                    null
                },
            )
            item.corner?.let { label ->
                // White on a dark chip in both schemes: it sits on the art.
                Text(
                    text = label,
                    color = Color.White,
                    fontSize = 11.sp,
                    fontWeight = FontWeight.Bold,
                    maxLines = 1,
                    modifier = Modifier
                        .align(Alignment.TopStart)
                        .padding(6.dp)
                        .clip(RoundedCornerShape(3.dp))
                        .background(Color.Black.copy(alpha = 0.69f))
                        .padding(horizontal = 5.dp, vertical = 2.dp),
                )
            }
        }
        val progress = item.progress
        if (progress != null && progress > MinVisibleProgress) {
            Box(
                Modifier
                    .padding(top = 7.dp)
                    .fillMaxWidth()
                    .height(3.dp)
                    .clip(RoundedCornerShape(2.dp))
                    .background(HaloColors.wash(0.18f)),
            ) {
                Box(
                    Modifier
                        .fillMaxWidth(fraction = progress.coerceAtMost(1f))
                        .fillMaxSize()
                        .background(HaloColors.Accent),
                )
            }
        }
        if (showLabel) {
            Text(
                text = item.title,
                color = HaloColors.TextDim,
                fontSize = 11.5.sp,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
                modifier = Modifier.padding(top = 6.dp),
            )
            item.subtitle?.takeIf { it.isNotBlank() }?.let { line ->
                Text(
                    text = line,
                    color = HaloColors.TextFaint,
                    fontSize = 10.5.sp,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.padding(top = 1.dp),
                )
            }
        }
    }
}

/** The title on a muted card, for art that is missing or does not load. */
@Composable
private fun BoxScope.SoftPosterPlaceholder(title: String) {
    Box(
        Modifier.matchParentSize().background(HaloColors.SurfaceHigh).padding(HaloSpacing.Sm),
        contentAlignment = Alignment.Center,
    ) {
        Text(
            text = title,
            color = HaloColors.TextMeta,
            fontSize = 12.sp,
            lineHeight = 15.sp,
            fontWeight = FontWeight.SemiBold,
            textAlign = TextAlign.Center,
            maxLines = 4,
            overflow = TextOverflow.Ellipsis,
        )
    }
}

/**
 * Fixed-column poster grid.
 *
 * [GridCells.Fixed] gives every cell an identical width and lets a partial final
 * row keep that width instead of stretching to fill, which is what the layout
 * wants — stretched trailing cells are glaring at high column counts.
 */
@Composable
fun PosterGrid(
    items: List<PosterItem>,
    columns: Int,
    onItemClick: (PosterItem) -> Unit,
    modifier: Modifier = Modifier,
    contentPadding: PaddingValues = PaddingValues(horizontal = HaloSpacing.Md),
    showLabels: Boolean = false,
    /** Cell spacing. Rows sit further apart than columns: a poster is half again
     *  as tall as it is wide, so equal gaps read as a tighter vertical rhythm. */
    horizontalGap: Dp = HaloLayout.PhonePosterGridGap,
    verticalGap: Dp = HaloLayout.PhonePosterGridRowGap,
    /**
     * Screen chrome above the first row, spanning the full width and scrolling
     * with the grid. A title and filter fixed above the grid instead would cost
     * the posters that height permanently, on the screen that has the least of
     * it to spare.
     */
    header: @Composable (() -> Unit)? = null,
    /** Opens a card's long-press menu; null leaves long presses doing nothing. */
    itemMenu: ((PosterItem) -> Unit)? = null,
    /** Below the last row, spanning the full width: a paged grid's loading or retry line. */
    footer: @Composable (() -> Unit)? = null,
    state: LazyGridState = rememberLazyGridState(),
) {
    LazyVerticalGrid(
        columns = GridCells.Fixed(columns),
        modifier = modifier,
        state = state,
        contentPadding = contentPadding,
        horizontalArrangement = Arrangement.spacedBy(horizontalGap),
        verticalArrangement = Arrangement.spacedBy(verticalGap),
    ) {
        if (header != null) {
            item(key = "grid-header", span = { GridItemSpan(maxLineSpan) }) { header() }
        }
        items(items = items, key = { it.key }) { item ->
            PosterCard(
                item = item,
                onClick = { onItemClick(item) },
                showLabel = showLabels,
                onLongPress = itemMenu?.let { open -> { open(item) } },
            )
        }
        if (footer != null) {
            item(key = "grid-footer", span = { GridItemSpan(maxLineSpan) }) { footer() }
        }
    }
}
