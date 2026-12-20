package com.lastprojects.halo.tv.browse

import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.grid.GridItemSpan
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.lazy.grid.rememberLazyGridState
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import com.lastprojects.halo.SessionGraph
import com.lastprojects.halo.api.MetaCard
import com.lastprojects.halo.screens.MetaRef
import com.lastprojects.halo.screens.ShelfPager
import com.lastprojects.halo.screens.ShelfSnapshot
import com.lastprojects.halo.screens.TitleMenus
import com.lastprojects.halo.tv.kit.TvButton
import com.lastprojects.halo.tv.kit.TvGrid
import com.lastprojects.halo.tv.kit.TvMetrics
import com.lastprojects.halo.tv.kit.TvPosterCard
import com.lastprojects.halo.tv.kit.TvType
import com.lastprojects.halo.tv.kit.defaultFocus
import com.lastprojects.halo.tv.kit.rememberFocus
import com.lastprojects.halo.tv.kit.rememberTvFocusMemory
import com.lastprojects.halo.ui.HaloColors
import com.lastprojects.halo.ui.HaloSkeleton
import com.lastprojects.halo.ui.metahubPosterUrl

/**
 * A row's "See all" on TV: everything the row held as a poster grid, going on
 * page by page for a catalog that pages ([ShelfPager], shared with the phone).
 * A page that fails says so under the grid with a Retry.
 */
@Composable
internal fun TvShelfScreen(graph: SessionGraph, snapshot: ShelfSnapshot?, navigation: TvBrowseNavigation, menus: TitleMenus) {
    val memory = rememberTvFocusMemory()
    val pager = remember(graph, snapshot) { snapshot?.paging?.let { ShelfPager(graph, snapshot.items, it) } }
    val items: List<MetaCard> = pager?.paging?.items ?: snapshot?.items.orEmpty()
    val gridState = rememberLazyGridState()
    if (pager != null) {
        // Keyed by the pager, so leaving the screen cancels a page in flight.
        LaunchedEffect(pager, gridState) { pager.loadWhenNearEnd(gridState) }
    }
    val count = "${items.size} ${if (items.size == 1) "title" else "titles"}"

    Column(Modifier.fillMaxSize().padding(top = TvMetrics.VerticalMargin)) {
        Column(Modifier.padding(start = GridStart, bottom = 12.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
            Text(snapshot?.title ?: "Catalog", style = TvType.Title)
            Text(listOfNotNull(snapshot?.source, count).joinToString(" · "), style = TvType.Meta.copy(color = HaloColors.TextDim))
        }
        if (items.isEmpty()) {
            TvBodyMessage(
                "Nothing to show here any more. Go back to see this row again.",
                retryModifier = Modifier.defaultFocus(memory, "back"),
                onRetry = navigation.back,
                actionLabel = "Go back",
            )
            return@Column
        }
        // The posters fill their columns, so the grid ends at the page's right margin.
        BoxWithConstraints {
        val posterWidth = (maxWidth - GridStart - TvMetrics.SideMargin - TvMetrics.CardGap * (GridColumns - 1)) / GridColumns
        TvGrid(
            columns = GridColumns,
            state = gridState,
            contentPadding = PaddingValues(
                start = GridStart,
                end = TvMetrics.SideMargin,
                // Room for a focused poster's growth and its ring, which the grid would clip.
                top = 16.dp,
                bottom = TvMetrics.VerticalMargin + 24.dp,
            ),
        ) {
            items(items, key = { "${it.type}:${it.id}" }) { meta ->
                val key = "shelf/${meta.type}:${meta.id}"
                TvPosterCard(
                    title = meta.name,
                    type = meta.type,
                    posterUrl = meta.poster,
                    fallbackUrl = metahubPosterUrl(meta.id),
                    subtitle = meta.releaseInfo,
                    width = posterWidth,
                    onClick = { navigation.openDetail(MetaRef(meta.type, meta.id)) },
                    onMenu = { menus.openPoster(meta) },
                    modifier = if (meta == items.first()) Modifier.defaultFocus(memory, key) else Modifier.rememberFocus(memory, key),
                )
            }
            if (pager != null && (pager.loading || pager.failed)) {
                item(key = "footer", span = { GridItemSpan(maxLineSpan) }) {
                    Row(Modifier.fillMaxWidth().padding(vertical = 16.dp), horizontalArrangement = Arrangement.spacedBy(16.dp), verticalAlignment = Alignment.CenterVertically) {
                        if (pager.failed) {
                            Text("Couldn't load more.", style = TvType.Body)
                            TvButton("Retry", onClick = pager::retry, modifier = Modifier.rememberFocus(memory, "retry"))
                        } else {
                            HaloSkeleton(Modifier.padding(vertical = 4.dp).fillMaxWidth(0.3f))
                        }
                    }
                }
            }
        }
        }
    }
}

private const val GridColumns = 7

/** Where the heading and the grid start: the page margin and a little, past the focus ring. */
private val GridStart = TvMetrics.SideMargin + 8.dp
