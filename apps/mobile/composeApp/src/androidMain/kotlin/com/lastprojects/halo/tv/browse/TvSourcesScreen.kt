package com.lastprojects.halo.tv.browse

import com.lastprojects.halo.api.PlaybackNotice
import com.lastprojects.halo.screens.PlanNotice
import com.lastprojects.halo.screens.PlayAllowance
import com.lastprojects.halo.screens.PlayMeterLine
import com.lastprojects.halo.screens.PlaysUsed
import com.lastprojects.halo.screens.TitleArt
import com.lastprojects.halo.screens.rememberPlayAllowance
import com.lastprojects.halo.ui.HaloPalette
import android.util.Log
import androidx.activity.compose.LocalOnBackPressedDispatcherOwner
import androidx.compose.foundation.background
import androidx.compose.ui.draw.clip
import com.lastprojects.halo.browse.DetailChip
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.relocation.bringIntoViewRequester
import androidx.compose.foundation.relocation.BringIntoViewRequester
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.layout.layout
import androidx.compose.ui.Modifier
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.launch
import com.lastprojects.halo.api.AddonSource
import com.lastprojects.halo.api.Stream
import com.lastprojects.halo.browse.buildListing
import com.lastprojects.halo.browse.countLabel
import com.lastprojects.halo.browse.detailsFor
import com.lastprojects.halo.browse.filterCounts
import com.lastprojects.halo.browse.medalFor
import com.lastprojects.halo.browse.metaLine
import com.lastprojects.halo.browse.RankingDevice
import com.lastprojects.halo.browse.resolveSources
import com.lastprojects.halo.browse.sourceWarning
import com.lastprojects.halo.browse.StreamRankingInput
import com.lastprojects.halo.browse.sanitizeAddonName
import com.lastprojects.halo.browse.SourceDetails
import com.lastprojects.halo.browse.SourceEntry
import com.lastprojects.halo.browse.SourceFilter
import com.lastprojects.halo.browse.SourcesListing
import com.lastprojects.halo.browse.SourceSort
import com.lastprojects.halo.browse.SourceStatus
import com.lastprojects.halo.browse.VideoDecoderSupport
import com.lastprojects.halo.cache.QueryState
import com.lastprojects.halo.screens.safeAddonFailure
import com.lastprojects.halo.screens.streamsContentState
import com.lastprojects.halo.screens.StreamsContentState
import com.lastprojects.halo.SessionGraph
import com.lastprojects.halo.shell.StreamsRoute
import com.lastprojects.halo.sync.runtimeMinutes
import com.lastprojects.halo.tv.kit.defaultFocus
import com.lastprojects.halo.tv.kit.rememberFocus
import com.lastprojects.halo.tv.kit.rememberTvFocusMemory
import com.lastprojects.halo.tv.kit.TvButton
import com.lastprojects.halo.tv.kit.TvButtonStyle
import com.lastprojects.halo.tv.kit.TvFocusMemory
import com.lastprojects.halo.tv.kit.TvMetrics
import com.lastprojects.halo.tv.kit.TvRowSurface
import com.lastprojects.halo.tv.kit.TvSidePanel
import com.lastprojects.halo.tv.kit.TvSurface
import com.lastprojects.halo.tv.kit.TvSurfaceColors
import com.lastprojects.halo.tv.kit.TvType
import com.lastprojects.halo.tv.player.TvDolbyVisionSources
import com.lastprojects.halo.ui.HaloAsyncImage
import com.lastprojects.halo.ui.HaloColors
import com.lastprojects.halo.ui.HaloIcons
import com.lastprojects.halo.ui.HaloSkeleton
import com.lastprojects.halo.ui.MedalSize
import com.lastprojects.halo.ui.monoStyle
import com.lastprojects.halo.ui.QualityMedal

private val PanelWidth = 540.dp

/**
 * One video's sources on TV: a panel over the title's art, ranked and
 * filtered by the phone's own rules ([resolveSources], [buildListing]). Select
 * plays a source; Menu (or holding select) shows its file details. Sources
 * that must download before they play wait behind one row, as on the phone.
 * There is no download button: a TV keeps no downloads.
 *
 * Sources in a format this TV cannot play are left out altogether
 * ([resolveSources]' decoders), so the viewer never has to judge a codec.
 */
@Composable
internal fun TvSourcesScreen(
    graph: SessionGraph,
    route: StreamsRoute,
    /** What this TV's decoders play; null while they are still being read. */
    decoders: VideoDecoderSupport?,
    /** Dolby Vision sources this TV shows wrongly: left out when it has opened them, moved down by name. */
    dolbyVision: TvDolbyVisionSources,
    onPlay: (AddonSource, Stream) -> Unit,
) {
    val memory = rememberTvFocusMemory()
    val scope = rememberCoroutineScope()
    val meta by remember(graph, route.type, route.metaId) { graph.browse.meta(route.type, route.metaId) }.collectAsState(QueryState())
    val runtimeSeconds = (runtimeMinutes(meta.value?.runtime) ?: 0) * 60.0
    // This TV's measured line, which the sources are ranked for, as on the phone.
    val lineMbps = remember(graph) { graph.lineSpeed.current() }
    val device = remember(lineMbps) { RankingDevice(lineMbps) }
    val query by remember(graph, route.type, route.videoId) {
        graph.browse.streams(route.type, route.videoId, StreamRankingInput(device.lineMbps, runtimeSeconds))
    }.collectAsState(QueryState())
    val allowance = rememberPlayAllowance(graph, route.type, route.videoId, query)
    val state = streamsContentState(query)
    val answer = state as? StreamsContentState.Sources
    val adjusted = remember(answer?.groups, answer?.failures, runtimeSeconds, decoders, device, dolbyVision.revision) {
        if (answer == null || decoders == null) {
            null
        } else {
            dolbyVision.adjust(resolveSources(answer.groups, answer.failures, runtimeSeconds, decoders, device))
        }
    }
    val resolve = adjusted?.resolve
    LaunchedEffect(adjusted) {
        val result = adjusted ?: return@LaunchedEffect
        if (result.leftOut > 0 || result.movedDown > 0) {
            Log.i(
                LogTag,
                "sources: ${result.leftOut} left out as Dolby Vision this TV showed wrongly, " +
                    "${result.movedDown} named only Dolby Vision moved down",
            )
        }
        if (result.resolve.unplayableCount > 0) {
            Log.i(LogTag, "sources: ${result.resolve.pool.size} listed, ${result.resolve.unplayableCount} left out as not playable on this TV")
        }
    }
    var filter by remember { mutableStateOf(SourceFilter.All) }
    var sort by remember { mutableStateOf(SourceSort.Recommended) }
    var sortOpen by remember { mutableStateOf(false) }
    var revealAll by remember { mutableStateOf(false) }
    var details by remember { mutableStateOf<Pair<SourceEntry, SourceDetails>?>(null) }
    val retry: () -> Unit = { scope.launch { runCatching { graph.browse.retryStreams(route.type, route.videoId) } } }
    // Each state replaces the panel's content and the control that had focus
    // with it (a cached failure's Try again when the fresh answer arrives), so
    // the new content takes focus. Before its items compose, so they see it.
    val contentKind = state::class
    remember(contentKind) {
        memory.contentReplaced(gone = if (state is StreamsContentState.Sources) RetryFocusKey else null)
    }

    Box(Modifier.fillMaxSize().background(HaloColors.Background)) {
        // The title behind the panel, dimmed: where the sources belong.
        HaloAsyncImage(
            url = meta.value?.background ?: route.episodeThumbnail ?: route.poster,
            contentDescription = null,
            modifier = Modifier.fillMaxSize(),
            contentScale = ContentScale.Crop,
        )
        Box(Modifier.fillMaxSize().background(HaloColors.Background.copy(alpha = 0.82f)))
        Column(
            Modifier.padding(start = TvMetrics.SideMargin + 8.dp, top = TvMetrics.VerticalMargin + 8.dp).width(320.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            // The title's own logo when it has one, else its name, quieter than the panel.
            TitleArt(
                name = route.showTitle,
                logo = meta.value?.logo,
                logoMaxWidth = 320.dp,
                logoMaxHeight = 96.dp,
                logoPending = meta.value == null && meta.error == null,
            ) {
                Text(route.showTitle, style = TvType.Hero.copy(color = HaloColors.TextMeta), maxLines = 3)
            }
        }

        Column(
            Modifier
                .align(Alignment.CenterEnd)
                .width(PanelWidth)
                .fillMaxHeight()
                .shadow(32.dp)
                .background(HaloColors.Surface)
                .padding(start = 32.dp, end = TvMetrics.SideMargin, top = TvMetrics.VerticalMargin + 8.dp, bottom = TvMetrics.VerticalMargin),
            verticalArrangement = Arrangement.spacedBy(4.dp),
        ) {
            route.sourcesKicker?.let { Text(withEpisodeLabels(it), style = TvType.Overline) }
            Text(withEpisodeLabels(route.sourcesTitle), style = TvType.Title, maxLines = 1, overflow = TextOverflow.Ellipsis)
            // The order sits at the end of the count line, so the quality
            // pills below keep one line to themselves.
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(
                    when (state) {
                        is StreamsContentState.Loading -> "Asking your addons…"
                        is StreamsContentState.Sources -> resolve?.summary.orEmpty()
                        else -> ""
                    },
                    style = TvType.Meta.copy(color = HaloColors.TextDim),
                    modifier = Modifier.weight(1f),
                )
                if (state is StreamsContentState.Sources && resolve?.pool?.isNotEmpty() == true) {
                    SortPill(label = sort.label, onClick = { sortOpen = true }, modifier = Modifier.rememberFocus(memory, "sort"))
                }
            }
            allowance.meter?.takeUnless { state is StreamsContentState.HeldBack }?.let { PlayMeterLine(it, Modifier.padding(top = 4.dp)) }
            // The list keeps room round itself for focus rings; it reaches into the
            // panel's padding by that much, so its rows line up with the heading.
            Box(Modifier.weight(1f).padding(top = 16.dp).bleed(ListInset)) {
                when (state) {
                    is StreamsContentState.Loading -> Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                        repeat(4) { HaloSkeleton(Modifier.fillMaxWidth().height(64.dp)) }
                    }
                    is StreamsContentState.RequestFailure -> Failure(state.message, memory, retry)
                    is StreamsContentState.AllAddonsFailed -> Failure(
                        "No addons could load sources. " + state.failures.joinToString(" ") { safeAddonFailure(it) },
                        memory,
                        retry,
                    )
                    is StreamsContentState.NoSources -> Failure(NoSourcesMessage, memory, retry)
                    is StreamsContentState.HeldBack -> HeldBack(allowance, memory)
                    is StreamsContentState.Sources -> {
                        val result = resolve
                        if (result == null && decoders == null) {
                            // The decoders are read once, and long before an
                            // answer usually arrives; this covers the rare wait.
                            Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                                repeat(4) { HaloSkeleton(Modifier.fillMaxWidth().height(64.dp)) }
                            }
                        } else if (result == null || result.pool.isEmpty()) {
                            val unplayable = result?.unplayableCount ?: 0
                            Failure(if (unplayable > 0) unplayableMessage(unplayable) else NoSourcesMessage, memory, retry)
                        } else {
                            val listing = remember(result, filter, sort, revealAll) {
                                buildListing(result, filter, sort, revealAll)
                            }
                            val entries = remember(listing) { listedEntries(listing) }
                            val counts = remember(result) { filterCounts(result.pool) }
                            val heaviest = remember(result) { result.pool.maxOfOrNull { it.neededMbps } ?: 0.0 }
                            // Some addons failed while others answered: said once,
                            // above the list, with a way to ask them again.
                            val failureText = state.refreshFailure ?: when (state.failures.size) {
                                0 -> null
                                1 -> safeAddonFailure(state.failures.single())
                                else -> "${state.failures.size} addons could not load sources."
                            }
                            SourcesList(
                                entries = entries,
                                hiddenCount = listing.hiddenCount,
                                empty = listing.empty,
                                filter = filter,
                                counts = counts,
                                notice = allowance.notice,
                                failureText = failureText,
                                retrying = state.isFetching,
                                memory = memory,
                                onFilter = { filter = it },
                                onRetry = retry,
                                onReveal = {
                                    // The button goes away with the press, so focus moves to
                                    // the first source it brings into view.
                                    val shown = entries.mapTo(HashSet()) { it.key }
                                    listedEntries(buildListing(result, filter, sort, revealAll = true))
                                        .firstOrNull { it.key !in shown }
                                        ?.let { memory.focusWhenShown(sourceFocusKey(it)) }
                                    revealAll = true
                                },
                                onPlay = { onPlay(it.addon, it.stream) },
                                onDetails = { details = it to detailsFor(it, heaviest) },
                            )
                        }
                    }
                }
            }
            if (state !is StreamsContentState.HeldBack) Text("Press select to play · Menu for file details", style = TvType.Caption, modifier = Modifier.padding(top = 8.dp))
        }

        details?.let { (entry, facts) ->
            SourceDetailsPanel(entry, facts, onPlay = { details = null; onPlay(entry.addon, entry.stream) }, onDismiss = { details = null })
        }
        if (sortOpen) {
            SortPanel(
                selected = sort,
                onSelect = {
                    sort = it
                    sortOpen = false
                },
                onDismiss = { sortOpen = false },
            )
        }
    }
}

/** The orders the list can take, the current one checked. */
@Composable
private fun SortPanel(selected: SourceSort, onSelect: (SourceSort) -> Unit, onDismiss: () -> Unit) {
    TvSidePanel(title = "Sort sources", onDismiss = onDismiss, width = 400.dp) {
        SourceSort.entries.forEach { option ->
            TvRowSurface(
                title = option.label,
                onClick = { onSelect(option) },
                modifier = Modifier.semantics { if (option == selected) stateDescription = "Selected" },
                trailing = { if (option == selected) Icon(HaloIcons.Check, contentDescription = null, tint = HaloColors.AccentLight) },
            )
        }
    }
}

/** Addons that failed while others answered, with a way to ask them again. */
@Composable
private fun PartialFailure(text: String, retrying: Boolean, onRetry: () -> Unit, modifier: Modifier = Modifier) {
    Row(
        Modifier
            .fillMaxWidth()
            .background(HaloColors.Gold.copy(alpha = 0.1f), RoundedCornerShape(12.dp))
            .padding(start = 16.dp, end = 8.dp, top = 8.dp, bottom = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Text(text, style = TvType.Meta.copy(color = HaloColors.Gold), maxLines = 2, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
        TvButton(if (retrying) "Trying…" else "Try again", onClick = onRetry, enabled = !retrying, modifier = modifier)
    }
}

/** Nothing to pick from until the plan allows it, so the only way on is back. */
@Composable
private fun HeldBack(allowance: PlayAllowance, memory: TvFocusMemory) {
    val back = LocalOnBackPressedDispatcherOwner.current?.onBackPressedDispatcher
    Column(Modifier.padding(horizontal = ListInset, vertical = 24.dp), verticalArrangement = Arrangement.spacedBy(24.dp)) {
        PlaysUsed(allowance)
        TvButton("Back", onClick = { back?.onBackPressed() }, modifier = Modifier.defaultFocus(memory, "held-back"))
    }
}

@Composable
private fun Failure(message: String, memory: TvFocusMemory, onRetry: () -> Unit) {
    Column(verticalArrangement = Arrangement.spacedBy(16.dp)) {
        Text(message, style = TvType.Body)
        TvButton("Try again", onClick = onRetry, modifier = Modifier.defaultFocus(memory, RetryFocusKey))
    }
}

@Composable
private fun SourcesList(
    entries: List<SourceEntry>,
    hiddenCount: Int,
    empty: Boolean,
    filter: SourceFilter,
    counts: Map<SourceFilter, Int>,
    /** Why the server's own sources are missing from the list. */
    notice: PlaybackNotice?,
    failureText: String?,
    retrying: Boolean,
    memory: TvFocusMemory,
    onFilter: (SourceFilter) -> Unit,
    onRetry: () -> Unit,
    onReveal: () -> Unit,
    onPlay: (SourceEntry) -> Unit,
    onDetails: (SourceEntry) -> Unit,
) {
    ProvideVerticalPivot(pivot = 8.dp) {
        LazyColumn(
            state = rememberLazyListState(),
            verticalArrangement = Arrangement.spacedBy(8.dp),
            contentPadding = PaddingValues(top = 6.dp, bottom = 12.dp, start = ListInset, end = ListInset),
        ) {
            notice?.let { held ->
                item(key = "plan-notice") { PlanNotice(held) }
            }
            failureText?.let { text ->
                item(key = "failures") {
                    PartialFailure(text, retrying, onRetry, Modifier.rememberFocus(memory, "partial-retry"))
                }
            }
            item(key = "filters") {
                // The qualities wrap onto a second line when they do not fit the
                // panel, rather than scrolling sideways and cutting a pill.
                // Coming back up from the sources, the list would stop as soon as
                // the pill itself shows, flush with its top, cutting the focus
                // ring. Asking for the whole row, padding and all, instead
                // keeps room above it; the list keeps the larger request.
                val rowInView = remember { BringIntoViewRequester() }
                val scope = rememberCoroutineScope()
                FlowRow(
                    Modifier
                        .bringIntoViewRequester(rowInView)
                        .onFocusChanged { if (it.hasFocus) scope.launch { rowInView.bringIntoView() } }
                        .padding(top = 6.dp, bottom = 14.dp),
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                    verticalArrangement = Arrangement.spacedBy(10.dp),
                ) {
                    SourceFilter.entries.forEach { option ->
                        val count = counts[option] ?: 0
                        if (option != SourceFilter.All && count == 0) return@forEach
                        FilterPill(
                            label = option.label,
                            count = count,
                            selected = option == filter,
                            onClick = { onFilter(option) },
                            modifier = Modifier.rememberFocus(memory, "filter/${option.name}"),
                        )
                    }
                }
            }
            if (empty) {
                item(key = "empty") { Text("No sources at this quality.", style = TvType.Body) }
            }
            items(entries, key = { it.key }) { entry ->
                SourceRow(
                    entry = entry,
                    onClick = { onPlay(entry) },
                    onMenu = { onDetails(entry) },
                    modifier = if (entry == entries.first()) {
                        Modifier.defaultFocus(memory, sourceFocusKey(entry))
                    } else {
                        Modifier.rememberFocus(memory, sourceFocusKey(entry))
                    },
                )
            }
            if (hiddenCount > 0) {
                item(key = "more") {
                    TvRowSurface(
                        title = "Show $hiddenCount more",
                        hint = "These download before they play",
                        onClick = onReveal,
                        modifier = Modifier.rememberFocus(memory, "more"),
                    )
                }
            }
        }
    }
}

/** The listing's rows in screen order: the pick first, then each group's. */
private fun listedEntries(listing: SourcesListing): List<SourceEntry> =
    listOfNotNull(listing.pick) + listing.groups.flatMap { it.entries }

private fun sourceFocusKey(entry: SourceEntry): String = "source/${entry.key}"

private const val RetryFocusKey = "retry"

/** Room at either end of the pill row for a focused pill's ring and growth. */
/** Room round the list for a focused row's ring and growth. */
private val ListInset = 6.dp

/**
 * Lays the content out [by] wider on each side than the space it is given
 * and centred on it: room for focus rings that sits outside the edge the
 * content lines up with.
 */
private fun Modifier.bleed(by: Dp): Modifier = layout { measurable, constraints ->
    val extra = by.roundToPx() * 2
    val wider = if (constraints.hasBoundedWidth) {
        constraints.copy(minWidth = constraints.minWidth + extra, maxWidth = constraints.maxWidth + extra)
    } else {
        constraints
    }
    val placeable = measurable.measure(wider)
    val width = (placeable.width - extra).coerceAtLeast(0)
    layout(width, placeable.height) { placeable.place(-extra / 2, 0) }
}

@Composable
private fun FilterPill(label: String, count: Int, selected: Boolean, onClick: () -> Unit, modifier: Modifier = Modifier) {
    TvSurface(
        onClick = onClick,
        modifier = modifier.height(34.dp),
        cornerRadius = 17.dp,
        colors = if (selected) TvSurfaceColors(HaloColors.Text, HaloColors.Primary) else TvSurfaceColors(HaloColors.FieldFill, HaloColors.SurfaceHigh),
        contentAlignment = Alignment.Center,
    ) {
        Row(Modifier.padding(horizontal = 14.dp), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            Text(label, color = if (selected) HaloColors.OnPrimary else HaloColors.TextMeta, fontSize = 14.sp, fontWeight = FontWeight.Bold)
            Text("$count", color = if (selected) HaloColors.OnPrimary.copy(alpha = 0.6f) else HaloColors.TextDim, fontSize = 14.sp)
        }
    }
}

/** The list's order, as a pill after the quality filters; opens the orders. */
@Composable
private fun SortPill(label: String, onClick: () -> Unit, modifier: Modifier = Modifier) {
    TvSurface(
        onClick = onClick,
        modifier = modifier.height(34.dp).semantics { contentDescription = "Sort: $label" },
        cornerRadius = 17.dp,
        colors = TvSurfaceColors(HaloColors.FieldFill, HaloColors.SurfaceHigh),
        contentAlignment = Alignment.Center,
    ) {
        Row(Modifier.padding(start = 12.dp, end = 10.dp), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            // The sort icon says what the pill is; the words would not fit beside the qualities.
            Icon(HaloIcons.Sort, contentDescription = null, tint = HaloColors.TextDim, modifier = Modifier.size(16.dp))
            Text(label, color = HaloColors.TextMeta, fontSize = 14.sp, fontWeight = FontWeight.Bold)
            Icon(HaloIcons.ChevronDown, contentDescription = null, tint = HaloColors.TextDim, modifier = Modifier.size(16.dp))
        }
    }
}

private fun statusColor(status: SourceStatus): Color = when (status) {
    SourceStatus.Instant -> HaloPalette.Dark.success
    SourceStatus.Caching -> HaloPalette.Dark.gold
    SourceStatus.Uncached, SourceStatus.Unknown -> HaloPalette.Dark.textDim
}

@Composable
private fun SourceRow(entry: SourceEntry, onClick: () -> Unit, onMenu: () -> Unit, modifier: Modifier = Modifier) {
    val medal = medalFor(entry.info)
    val warning = sourceWarning(entry)
    TvSurface(
        onClick = onClick,
        onMenu = onMenu,
        modifier = modifier
            .fillMaxWidth()
            // Taller only for the caution line, so every other row keeps its size.
            .height(if (warning == null) 68.dp else 86.dp)
            .semantics {
                contentDescription = listOfNotNull(
                    listOfNotNull(medal.plate, medal.tag).joinToString(" "),
                    entry.status.label,
                    metaLine(entry.info),
                    warning,
                ).joinToString(", ")
            },
        cornerRadius = 14.dp,
        colors = TvSurfaceColors(Color.White.copy(alpha = 0.03f), HaloColors.SurfaceHigh),
        focusScale = TvMetrics.RowFocusScale,
        ringBackground = HaloColors.Surface,
    ) {
        Row(
            Modifier.fillMaxSize().padding(horizontal = 16.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(18.dp),
        ) {
            QualityMedal(medal, size = MedalSize.Large)
            Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Box(Modifier.size(7.dp).background(statusColor(entry.status), CircleShape))
                    Text(entry.status.label, color = statusColor(entry.status), fontSize = 16.sp, fontWeight = FontWeight.SemiBold, maxLines = 1)
                }
                Text(
                    listOf(metaLine(entry.info), sanitizeAddonName(entry.addon.name)).filter { it.isNotBlank() }.joinToString(" · "),
                    style = monoStyle(13.sp, FontWeight.Medium, color = HaloColors.TextDim, letterSpacing = 0.5.sp),
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                // In the caution ink the panel already uses for addons that failed.
                warning?.let {
                    Text(it, style = TvType.Meta.copy(color = HaloColors.Gold), maxLines = 1, overflow = TextOverflow.Ellipsis)
                }
            }
        }
    }
}

@Composable
private fun SourceDetailsPanel(entry: SourceEntry, facts: SourceDetails, onPlay: () -> Unit, onDismiss: () -> Unit) {
    TvSidePanel(title = "File details", subtitle = entry.status.label, onDismiss = onDismiss, width = 480.dp) {
        LazyColumn(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(10.dp)) {
            item { QualityMedal(medalFor(entry.info), size = MedalSize.Large) }
            item { Fact("Picture", listOf(facts.resolution), facts.pictureChips) }
            item { Fact("Sound", listOf(facts.sound), facts.audioLanguages) }
            if (facts.subtitles.isNotEmpty()) item { Fact("Subtitles", emptyList(), facts.subtitles) }
            item { Fact("From", listOf(facts.provider, facts.cacheLabel)) }
            item { Fact("Needs", listOf(facts.mbpsLabel, facts.bandwidthNote).filter { it.isNotBlank() }) }
            entry.info.filename.takeIf { it.isNotBlank() }?.let { name ->
                item { Text(name, style = monoStyle(12.sp, FontWeight.Medium, color = HaloColors.TextDim), maxLines = 3) }
            }
        }
        TvButton("Play this source", onClick = onPlay, style = TvButtonStyle.Primary)
    }
}

@Composable
private fun Fact(label: String, values: List<String>, chips: List<DetailChip> = emptyList()) {
    Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
        Text(label.uppercase(), style = TvType.Overline)
        val text = values.filter { it.isNotBlank() }.joinToString(" · ")
        if (text.isNotEmpty()) Text(text, style = TvType.Meta, maxLines = 2, overflow = TextOverflow.Ellipsis)
        // Formats and languages are tags, drawn as chips as on the phone's sheet,
        // not run into the sentence-case line beside them.
        if (chips.isNotEmpty()) {
            FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                chips.forEach { chip ->
                    Text(
                        chip.label,
                        style = monoStyle(
                            12.sp,
                            FontWeight.SemiBold,
                            color = if (chip.muted) HaloColors.Text.copy(alpha = 0.45f) else HaloColors.Text,
                            letterSpacing = 0.8.sp,
                        ),
                        modifier = Modifier
                            .clip(RoundedCornerShape(4.dp))
                            .background(HaloColors.wash(if (chip.muted) 0.06f else 0.08f))
                            .padding(horizontal = 8.dp, vertical = 5.dp),
                    )
                }
            }
        }
    }
}

/** Every source the addons offered is in a format this TV cannot play. */
private fun unplayableMessage(count: Int): String =
    if (count == 1) {
        "Found 1 source, but it isn't in a format this TV can play."
    } else {
        "Found ${countLabel(count, "source", "sources")}, but none in a format this TV can play."
    }

private const val NoSourcesMessage =
    "None of your addons offered a source for this. Add a streaming addon in Settings, or try again later."

private const val LogTag = "HALO_TV"
