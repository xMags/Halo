package com.lastprojects.halo.tv.browse

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.gestures.BringIntoViewSpec
import androidx.compose.foundation.gestures.LocalBringIntoViewSpec
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.ui.unit.Dp
import com.lastprojects.halo.tv.kit.TvPivotBringIntoViewSpec
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.gestures.animateScrollBy
import androidx.compose.foundation.lazy.LazyListState
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.ui.focus.onFocusChanged
import kotlinx.coroutines.launch
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.draw.clip
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.CancellationException
import com.lastprojects.halo.api.HaloApiException
import com.lastprojects.halo.api.MetaPreview
import com.lastprojects.halo.people.creditLine
import com.lastprojects.halo.people.departmentLabel
import com.lastprojects.halo.people.exactNamePerson
import com.lastprojects.halo.people.filmography
import com.lastprojects.halo.people.FilmographyFilter
import com.lastprojects.halo.people.filmographyFilters
import com.lastprojects.halo.people.hasRole
import com.lastprojects.halo.people.PersonCredit
import com.lastprojects.halo.people.PersonDetail
import com.lastprojects.halo.screens.MetaRef
import com.lastprojects.halo.screens.TitleMenus
import com.lastprojects.halo.SessionGraph
import com.lastprojects.halo.tv.kit.defaultFocus
import com.lastprojects.halo.tv.kit.rememberFocus
import com.lastprojects.halo.tv.kit.rememberTvFocusMemory
import com.lastprojects.halo.tv.kit.TvButton
import com.lastprojects.halo.tv.kit.TvButtonStyle
import com.lastprojects.halo.tv.kit.TvFocusMemory
import com.lastprojects.halo.tv.kit.TvMetrics
import com.lastprojects.halo.tv.kit.TvPosterCard
import com.lastprojects.halo.tv.kit.TvReadingPanel
import com.lastprojects.halo.tv.kit.TvType
import com.lastprojects.halo.ui.HaloAsyncImage
import com.lastprojects.halo.ui.HaloColors
import com.lastprojects.halo.ui.metahubPosterUrl

private sealed interface PersonLoad {
    data object Loading : PersonLoad
    data class Loaded(val detail: PersonDetail) : PersonLoad
    data class Failed(val message: String, val canRetry: Boolean) : PersonLoad
}

/** The narrowest a credit's poster gets; the grid fits as many as the width takes and widens them to fill the row. */
private val CreditPosterMinWidth = 112.dp
private val GridStart = TvMetrics.SideMargin + 8.dp

/**
 * A person on TV: who they are and their films and series, newest first,
 * with the same role filter as the phone. Opened by TMDB id, or by name when
 * the cast entry gave no id; a name nobody has exactly says so, since a TV
 * cannot open the web search the phone falls back on.
 */
@Composable
internal fun TvPersonScreen(
    graph: SessionGraph,
    tmdbId: Long,
    name: String,
    photo: String?,
    navigation: TvBrowseNavigation,
    menus: TitleMenus,
) {
    val memory = rememberTvFocusMemory()
    var biographyOpen by remember { mutableStateOf(false) }
    var biographyCut by remember { mutableStateOf(false) }
    val capabilitiesState by graph.capabilities.state.collectAsState()
    var attempt by remember { mutableIntStateOf(0) }
    var load by remember(tmdbId, name) { mutableStateOf<PersonLoad>(PersonLoad.Loading) }
    var filter by rememberSaveable { mutableStateOf(FilmographyFilter.All) }

    LaunchedEffect(graph, tmdbId, name, capabilitiesState.settled, capabilitiesState.capabilities.people, attempt) {
        if (!capabilitiesState.settled) return@LaunchedEffect
        if (!capabilitiesState.capabilities.people) {
            load = PersonLoad.Failed("This page needs a Halo server that supports people search.", canRetry = false)
            return@LaunchedEffect
        }
        load = PersonLoad.Loading
        load = try {
            val id = if (tmdbId > 0) tmdbId else exactNamePerson(graph.backend.searchPeople(name).people, name)?.tmdbId
            if (id == null) {
                PersonLoad.Failed("Nobody named $name was found.", canRetry = false)
            } else {
                PersonLoad.Loaded(graph.backend.getPerson(id))
            }
        } catch (cancellation: CancellationException) {
            throw cancellation
        } catch (failure: Exception) {
            if (failure is HaloApiException && failure.status == 404) {
                PersonLoad.Failed("The server doesn't know this person.", canRetry = false)
            } else {
                PersonLoad.Failed("The server did not answer. Try again in a moment.", canRetry = true)
            }
        }
    }

    val detail = (load as? PersonLoad.Loaded)?.detail
    val shownName = detail?.person?.name ?: name
    val credits = detail?.credits.orEmpty()
    // A single role every credit holds would list the same titles as All, so
    // the choice is left out rather than offering two chips that do nothing.
    val filters = filmographyFilters(credits).let { all ->
        val only = all.getOrNull(1)
        if (all.size == 2 && only != null && credits.all { hasRole(it, only) }) all.take(1) else all
    }
    val shownFilter = if (filter in filters) filter else FilmographyFilter.All
    val shown = filmography(credits, shownFilter)

    Box(Modifier.fillMaxSize()) {
        PersonBody(
            detail = detail,
            load = load,
            shownName = shownName,
            photo = photo,
            filters = filters,
            shownFilter = shownFilter,
            shown = shown,
            memory = memory,
            menus = menus,
            navigation = navigation,
            biographyCut = biographyCut,
            onBiographyCut = { biographyCut = it },
            onReadMore = { biographyOpen = true },
            onFilter = { filter = it },
            onRetry = { attempt += 1 },
        )
        val biography = detail?.person?.biography
        if (biographyOpen && biography != null) {
            TvReadingPanel(title = shownName, onDismiss = { biographyOpen = false }) {
                Text(biography, style = TvType.Body.copy(fontSize = 17.sp, lineHeight = 26.sp))
            }
        }
    }
}

/**
 * The page's scrolling: [ProvideVerticalPivot]'s, except for a title already
 * wholly on screen whose caption runs past the bottom safe margin. That one
 * is nudged up only as far as its caption needs, never past the pivot. The
 * first row of titles is that case as the page opens, and pinning it at the
 * pivot would push the photo and name off screen.
 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun ProvidePersonPivot(pivot: Dp, content: @Composable () -> Unit) {
    val density = LocalDensity.current
    val pivotPx = with(density) { pivot.toPx() }
    val marginPx = with(density) { (TvMetrics.VerticalMargin + CaptionRoom).toPx() }
    val spec = remember(pivotPx, marginPx) {
        val pinned = TvPivotBringIntoViewSpec(pivotPx, stayWhenVisible = true, endMarginPx = marginPx)
        object : BringIntoViewSpec {
            override fun calculateScrollDistance(offset: Float, size: Float, containerSize: Float): Float {
                val onScreen = offset >= 0f && offset + size <= containerSize
                val nudge = offset + size - (containerSize - marginPx)
                if (onScreen && nudge > 0f && offset - nudge >= pivotPx) return nudge
                return pinned.calculateScrollDistance(offset, size, containerSize)
            }
        }
    }
    CompositionLocalProvider(LocalBringIntoViewSpec provides spec, content = content)
}

/**
 * Scrolls as near the top as lets the item with [key] end above the bottom
 * safe margin: the whole head when the row fits under it, otherwise only as
 * far as the row overflows.
 */
private suspend fun LazyListState.showHeadWith(key: Any, bottomMarginPx: Int) {
    // The offsets below are measured from the top of the list, which is
    // only known while its first item is laid out.
    if (firstVisibleItemIndex != 0) scrollToItem(0)
    val info = layoutInfo
    val row = info.visibleItemsInfo.firstOrNull { it.key == key } ?: return
    val rowEndFromTop = firstVisibleItemScrollOffset + row.offset + row.size
    val target = (rowEndFromTop - (info.viewportEndOffset - bottomMarginPx)).coerceAtLeast(0)
    animateScrollBy((target - firstVisibleItemScrollOffset).toFloat())
}

@Composable
private fun PersonBody(
    detail: PersonDetail?,
    load: PersonLoad,
    shownName: String,
    photo: String?,
    filters: List<FilmographyFilter>,
    shownFilter: FilmographyFilter,
    shown: List<PersonCredit>,
    memory: TvFocusMemory,
    menus: TitleMenus,
    navigation: TvBrowseNavigation,
    biographyCut: Boolean,
    onBiographyCut: (Boolean) -> Unit,
    onReadMore: () -> Unit,
    onFilter: (FilmographyFilter) -> Unit,
    onRetry: () -> Unit,
) {
    val listState = rememberLazyListState()
    val scope = rememberCoroutineScope()
    val safeMarginPx = with(LocalDensity.current) { TvMetrics.VerticalMargin.roundToPx() }
    // Posters per row and their width: as many as fit between the margins,
    // widened so the row ends at the right margin instead of short of it.
    BoxWithConstraints(Modifier.fillMaxSize()) {
        val gridWidth = maxWidth - GridStart * 2
        val columns = ((gridWidth + TvMetrics.CardGap) / (CreditPosterMinWidth + TvMetrics.CardGap)).toInt().coerceAtLeast(1)
        val posterWidth = (gridWidth - TvMetrics.CardGap * (columns - 1)) / columns
        ProvidePersonPivot(pivot = 40.dp) {
            LazyColumn(
                state = listState,
                modifier = Modifier.fillMaxSize(),
                contentPadding = PaddingValues(top = TvMetrics.VerticalMargin + 8.dp, bottom = TvMetrics.VerticalMargin + 40.dp),
                verticalArrangement = Arrangement.spacedBy(TvMetrics.RowGap),
            ) {
                item(key = "head") {
                    Row(
                        Modifier
                            .padding(start = GridStart, end = TvMetrics.SideMargin)
                            // Read more is the only stop up here, and the list would
                            // stop the moment it came into view, leaving the photo,
                            // name and biography above it cut off: show the whole head.
                            .onFocusChanged { if (it.hasFocus) scope.launch { listState.animateScrollToItem(0) } },
                        horizontalArrangement = Arrangement.spacedBy(24.dp),
                    ) {
                        HaloAsyncImage(
                            url = detail?.person?.photo ?: photo,
                            contentDescription = shownName,
                            modifier = Modifier.size(112.dp, 168.dp).clip(RoundedCornerShape(14.dp)),
                        )
                        Column(Modifier.width(620.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                            departmentLabel(detail?.person?.knownFor).takeIf { it.isNotEmpty() }?.let { Text(it.uppercase(), style = TvType.Overline) }
                            Text(shownName, style = TvType.Hero)
                            detail?.person?.biography?.let { biography ->
                                Text(
                                    biography,
                                    style = TvType.Body.copy(lineHeight = TvType.Body.lineHeight),
                                    maxLines = 4,
                                    overflow = TextOverflow.Ellipsis,
                                    onTextLayout = { onBiographyCut(it.hasVisualOverflow) },
                                )
                                // Only when the four lines cut it short.
                                if (biographyCut) {
                                    TvButton("Read more", onClick = onReadMore, modifier = Modifier.rememberFocus(memory, "biography"))
                                }
                            }
                        }
                    }
                }
                when (val state = load) {
                    PersonLoad.Loading -> item(key = "loading") { TvSkeletonRow(columns, posterWidth, posterWidth * 1.5f) }
                    is PersonLoad.Failed -> item(key = "failed") {
                        TvBodyMessage(
                            state.message,
                            retryModifier = Modifier.defaultFocus(memory, "retry"),
                            // Nothing else on the page can take focus, so a failure
                            // that cannot be retried offers the way back instead.
                            onRetry = if (state.canRetry) onRetry else navigation.back,
                            actionLabel = if (state.canRetry) "Try again" else "Go back",
                        )
                    }
                    is PersonLoad.Loaded -> {
                        if (state.detail.partial) {
                            item(key = "partial") {
                                Text(
                                    "Still gathering this filmography. Some titles may be missing; open the page again in a moment.",
                                    style = TvType.Meta.copy(color = HaloColors.Gold),
                                    modifier = Modifier.padding(start = TvMetrics.SideMargin + 8.dp),
                                )
                            }
                        }
                        if (filters.size > 1) {
                            item(key = "filters") {
                                Row(Modifier.padding(start = TvMetrics.SideMargin + 8.dp), horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                                    filters.forEachIndexed { index, option ->
                                        val key = "filter/${option.name}"
                                        TvButton(
                                            option.label,
                                            onClick = { onFilter(option) },
                                            style = if (option == shownFilter) TvButtonStyle.Primary else TvButtonStyle.Secondary,
                                            modifier = if (index == 0) Modifier.defaultFocus(memory, key) else Modifier.rememberFocus(memory, key),
                                        )
                                    }
                                }
                            }
                        }
                        if (shown.isEmpty()) {
                            item(key = "empty") {
                                TvBodyMessage(
                                    "No films or series listed for $shownName yet.",
                                    retryModifier = Modifier.defaultFocus(memory, "back", ready = filters.size <= 1),
                                    // The filters take focus when there are any.
                                    onRetry = navigation.back.takeIf { filters.size <= 1 },
                                    actionLabel = "Go back",
                                )
                            }
                        }
                        val firstRowKey = shown.take(columns).joinToString { "${it.type}:${it.imdbId}" }
                        items(shown.chunked(columns), key = { row -> row.joinToString { "${it.type}:${it.imdbId}" } }) { row ->
                            val rowKey = row.joinToString { "${it.type}:${it.imdbId}" }
                            Row(
                                Modifier
                                    .padding(start = GridStart)
                                    // The first row takes focus as the page opens, and the
                                    // pivot would lift it to the top, pushing the photo and
                                    // name off screen. Keep the head in view instead, giving
                                    // up only what the row needs to fit above the safe margin.
                                    .onFocusChanged {
                                        if (it.hasFocus && rowKey == firstRowKey) {
                                            scope.launch { listState.showHeadWith(rowKey, safeMarginPx) }
                                        }
                                    },
                                horizontalArrangement = Arrangement.spacedBy(TvMetrics.CardGap),
                            ) {
                                row.forEach { credit ->
                                    val key = "credit/${credit.type}:${credit.imdbId}"
                                    TvPosterCard(
                                        title = credit.name,
                                        type = credit.type,
                                        posterUrl = credit.poster,
                                        fallbackUrl = metahubPosterUrl(credit.imdbId),
                                        subtitle = creditLine(credit),
                                        width = posterWidth,
                                        onClick = { navigation.openDetail(MetaRef(credit.type, credit.imdbId)) },
                                        // The same title menu every other poster opens.
                                        onMenu = {
                                            menus.openPoster(
                                                MetaPreview(id = credit.imdbId, type = credit.type, name = credit.name, poster = credit.poster, releaseInfo = credit.year),
                                            )
                                        },
                                        // With no role filter to start on, the first title takes focus.
                                        modifier = if (credit == shown.first() && filters.size <= 1) {
                                            Modifier.defaultFocus(memory, key)
                                        } else {
                                            Modifier.rememberFocus(memory, key)
                                        },
                                    )
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
