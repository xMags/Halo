package com.lastprojects.halo.tv.browse

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.wrapContentWidth
import androidx.compose.ui.unit.Dp
import com.lastprojects.halo.ui.HaloSkeleton
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.ui.graphics.vector.ImageVector
import com.lastprojects.halo.ui.HaloIcons
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusProperties
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.focus.onFocusChanged
import com.lastprojects.halo.browse.searchSuggestions
import com.lastprojects.halo.cache.QueryState
import com.lastprojects.halo.tv.kit.TvConfirmDialog
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.delay
import com.lastprojects.halo.SessionGraph
import com.lastprojects.halo.api.MetaPreview
import com.lastprojects.halo.browse.SearchDebounceMs
import com.lastprojects.halo.browse.SearchInput
import com.lastprojects.halo.browse.SearchRecentShown
import com.lastprojects.halo.browse.cappedQuery
import com.lastprojects.halo.browse.classifySearchInput
import com.lastprojects.halo.browse.isSearchableQuery
import com.lastprojects.halo.browse.scriptTrim
import com.lastprojects.halo.people.PersonSummary
import com.lastprojects.halo.screens.LinkActionNavigation
import com.lastprojects.halo.screens.MetaRef
import com.lastprojects.halo.screens.SearchFilter
import com.lastprojects.halo.screens.TitleMenus
import com.lastprojects.halo.screens.rememberLinkAction
import com.lastprojects.halo.screens.rememberSearchView
import com.lastprojects.halo.shell.PersonRoute
import com.lastprojects.halo.tv.kit.TvButton
import com.lastprojects.halo.tv.kit.TvButtonStyle
import com.lastprojects.halo.tv.kit.TvFocusMemory
import com.lastprojects.halo.tv.kit.TvMetrics
import com.lastprojects.halo.tv.kit.TvPosterCard
import com.lastprojects.halo.tv.kit.TvRow
import com.lastprojects.halo.tv.kit.TvRowSurface
import com.lastprojects.halo.tv.kit.TvSurface
import com.lastprojects.halo.tv.kit.TvSurfaceColors
import com.lastprojects.halo.tv.kit.TvTextField
import com.lastprojects.halo.tv.kit.TvType
import com.lastprojects.halo.tv.kit.defaultFocus
import com.lastprojects.halo.tv.kit.rememberFocus
import com.lastprojects.halo.tv.kit.rememberTvFocusMemory
import com.lastprojects.halo.ui.HaloAsyncImage
import com.lastprojects.halo.ui.HaloColors
import com.lastprojects.halo.ui.metahubPosterUrl

private val ResultPosterWidth = 112.dp
private const val ResultColumns = 6
private const val FieldMaxLength = 2048

/** The field's width, centred over the page as the desktop's is; a pasted link's card shares it. */
private val FieldWidth = 620.dp

/** The page's column: exactly the results grid, six posters and their gaps. */
private val ColumnWidth = ResultPosterWidth * ResultColumns + TvMetrics.CardGap * (ResultColumns - 1)

/**
 * Search on TV: one field (select opens the keyboard), recent searches while
 * it is empty, then the same results the phone shows from the same engine
 * ([rememberSearchView]): a top result, people, matches in the library, and
 * every other title, revealed once and never reshuffled. An IMDb or TVDB id
 * typed in is looked up as on the phone.
 */
@Composable
internal fun TvSearchScreen(graph: SessionGraph, navigation: TvBrowseNavigation, menus: TitleMenus) {
    val memory = rememberTvFocusMemory()
    val chosenKind = remember { FocusRequester() }
    val capabilitiesState by graph.capabilities.state.collectAsState()
    val capabilities = capabilitiesState.capabilities
    var term by rememberSaveable { mutableStateOf("") }
    var activeQuery by rememberSaveable { mutableStateOf("") }
    var filter by rememberSaveable { mutableStateOf(SearchFilter.All) }
    var attempt by remember { mutableIntStateOf(0) }
    val history by graph.searchHistory.terms.collectAsState()
    val library by remember(graph) { graph.library.observe() }.collectAsState(QueryState())
    val savedIds = remember(library.value) { library.value.orEmpty().filterNot { it.isRemoved }.map { it.id }.toSet() }
    // Suggestions show while the field or a suggestion has focus, until one is
    // picked or the text is searched; typing again brings them back.
    var fieldAreaFocused by remember { mutableStateOf(false) }
    var suggestionsDismissed by remember { mutableStateOf(false) }
    val firstSuggestion = remember { FocusRequester() }
    // The text last sent with the keyboard's Search key: sending the same text
    // again opens its top result, once its results have been seen.
    var submitted by remember { mutableStateOf<String?>(null) }
    var removing by remember { mutableStateOf<String?>(null) }

    // What the server offers is asked again on arrival when it could not be had.
    LaunchedEffect(graph) { graph.capabilities.refreshIfFailed() }

    val input = remember(term) { classifySearchInput(term.scriptTrim()) }
    val textMode = input is SearchInput.Text
    val query = if (textMode) activeQuery.scriptTrim() else ""
    val active = textMode && isSearchableQuery(query)
    val view = rememberSearchView(graph, query, active, filter, attempt)
    val action = rememberLinkAction(
        graph = graph,
        input = input,
        capabilities = capabilitiesState,
        navigation = LinkActionNavigation(navigation.openDetail, navigation.openPerson, navigation.play),
    )

    // Words wait for a pause in typing, as on the phone.
    LaunchedEffect(term, textMode) {
        if (!textMode) return@LaunchedEffect
        val capped = cappedQuery(term)
        if (!isSearchableQuery(capped)) {
            activeQuery = capped
            return@LaunchedEffect
        }
        delay(SearchDebounceMs)
        activeQuery = capped
    }

    /** Only words are remembered, never an id or a link. */
    fun record(value: String) {
        if (classifySearchInput(value.scriptTrim()) is SearchInput.Text && isSearchableQuery(value)) graph.searchHistory.add(value.scriptTrim())
    }
    fun searchNow(value: String) {
        val capped = cappedQuery(value)
        suggestionsDismissed = true
        term = capped
        activeQuery = capped
        record(capped)
    }
    fun openTitle(meta: MetaPreview) {
        record(query)
        navigation.openDetail(MetaRef(meta.type, meta.id))
    }
    fun openPerson(person: PersonSummary) {
        if (!capabilities.people || person.tmdbId <= 0) return
        record(query)
        navigation.openPerson(PersonRoute(person.tmdbId, person.name, person.photo))
    }
    /**
     * The keyboard's Search key. The first press searches what the field holds
     * and puts the keyboard away, so the results can be seen; pressing it again
     * on the same text opens the top result. A TV keyboard covers half the
     * screen, so a first press never jumps into a title nobody has seen.
     */
    // The field keeps the Search key's handler from the frame it began editing
    // in, before any results came in, so the handler reads these, never the
    // plain values of that frame.
    val currentView by rememberUpdatedState(view)
    val currentAction by rememberUpdatedState(action)
    fun submit() {
        val trimmed = term.scriptTrim()
        if (classifySearchInput(trimmed) !is SearchInput.Text) {
            currentAction?.primary?.run?.invoke()
            return
        }
        if (!isSearchableQuery(term)) return
        val capped = cappedQuery(term)
        val shown = currentView
        val top = shown.topMatch
        if (top != null && !shown.stale && capped == activeQuery && capped == submitted) {
            record(capped)
            navigation.openDetail(MetaRef(top.type, top.id))
            return
        }
        submitted = capped
        searchNow(capped)
    }

    val suggestions = if (fieldAreaFocused && !suggestionsDismissed && textMode) {
        searchSuggestions(history, cappedQuery(term), view.foundNames(cappedQuery(term)))
    } else {
        emptyList()
    }

    // The page is one column centred in the space beside the rail, as wide as
    // the results grid: the field, kinds, status, recent searches and legend
    // centre in it, and the top result, headings and rows share its edges.
    Box(Modifier.fillMaxSize()) {
        Column(
            Modifier
                .fillMaxSize()
                .padding(start = TvMetrics.RailWidth, top = TvMetrics.VerticalMargin),
        ) {
            // The field and its suggestions are one area: the suggestions stay while
            // focus is anywhere in it and go once it moves on to the results.
            Column(
                Modifier.onFocusChanged { fieldAreaFocused = it.hasFocus },
                verticalArrangement = Arrangement.spacedBy(16.dp),
            ) {
                Box(Modifier.centeredIn(FieldWidth)) {
                    TvTextField(
                        value = term,
                        onValueChange = {
                            suggestionsDismissed = false
                            term = it.take(FieldMaxLength)
                        },
                        label = "Search",
                        placeholder = if (capabilities.people) "Films, series and people, or a link" else "Films and series, or a link",
                        imeAction = ImeAction.Search,
                        onSubmit = ::submit,
                    // Putting the keyboard away lands on the suggestions, the only
                    // way to reach them while it covers the remote's arrows.
                    onKeyboardDismissed = { if (suggestions.isNotEmpty()) runCatching { firstSuggestion.requestFocus() } },
                        modifier = Modifier.defaultFocus(memory, "field"),
                        // Down from the field lands on the first suggestion, else on the
                        // chosen kind, not on whichever tab sits straight below it.
                        down = when {
                            suggestions.isNotEmpty() -> firstSuggestion
                            active -> chosenKind
                            else -> null
                        },
                    )
                }
                if (suggestions.isNotEmpty()) {
                    FlowRow(
                        Modifier.centeredIn(ColumnWidth),
                        horizontalArrangement = Arrangement.spacedBy(12.dp, Alignment.CenterHorizontally),
                        verticalArrangement = Arrangement.spacedBy(12.dp),
                    ) {
                        suggestions.forEachIndexed { index, suggestion ->
                            TvButton(
                                suggestion,
                                onClick = { searchNow(suggestion) },
                                icon = HaloIcons.Search,
                                modifier = Modifier
                                    .then(if (index == 0) Modifier.focusRequester(firstSuggestion) else Modifier)
                                    .focusProperties { if (active) down = chosenKind },
                            )
                        }
                    }
                }
            }
            ProvideVerticalPivot(pivot = 48.dp) {
                LazyColumn(
                    state = rememberLazyListState(),
                    modifier = Modifier.fillMaxSize(),
                    contentPadding = PaddingValues(top = 20.dp, bottom = TvMetrics.VerticalMargin + 60.dp),
                    verticalArrangement = Arrangement.spacedBy(TvMetrics.RowGap),
                ) {
                    if (!textMode) {
                        action?.let { card ->
                            item(key = "link") {
                                TvRowSurface(
                                    title = card.title,
                                    hint = listOf(card.kicker, card.secondary).filter { it.isNotBlank() }.joinToString(" · "),
                                    onClick = { card.primary?.run?.invoke() },
                                    modifier = Modifier
                                        .centeredIn(FieldWidth)
                                        .rememberFocus(memory, "link"),
                                    trailing = { card.primary?.let { Text(it.label, style = TvType.Label.copy(color = HaloColors.AccentLight)) } },
                                )
                            }
                        }
                        return@LazyColumn
                    }
                    if (!active) {
                        val recent = history.take(SearchRecentShown)
                        if (recent.isNotEmpty()) {
                            item(key = "recent") {
                                RecentSearches(
                                    terms = recent,
                                    onSearch = ::searchNow,
                                    onRemove = { removing = it },
                                    onClear = { graph.searchHistory.clear() },
                                    memory = memory,
                                )
                            }
                        }
                        item(key = "hints") { SearchHints(people = capabilities.people, lookup = capabilities.lookup, magnets = capabilities.magnets) }
                        return@LazyColumn
                    }
                    item(key = "filters") {
                        Column(Modifier.centeredIn(ColumnWidth), horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(12.dp)) {
                            Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                                SearchFilter.entries.forEach { option ->
                                    Chip(
                                        option.label,
                                        selected = option == filter,
                                        onClick = { filter = option },
                                        modifier = Modifier
                                            .then(if (option == filter) Modifier.focusRequester(chosenKind) else Modifier)
                                            .rememberFocus(memory, "filter/${option.name}"),
                                    )
                                }
                            }
                            // The status, centred under the kinds, only while it has something to say.
                            view.status?.takeIf { it.text.isNotEmpty() }?.let { status ->
                                Text(
                                    status.text,
                                    style = TvType.Caption.copy(color = if (status.failed) HaloColors.Gold else HaloColors.TextDim),
                                    maxLines = 1,
                                    overflow = TextOverflow.Ellipsis,
                                    textAlign = TextAlign.Center,
                                )
                            }
                        }
                    }
                    when {
                        view.skeleton -> item(key = "loading") {
                            Row(Modifier.centeredIn(ColumnWidth), horizontalArrangement = Arrangement.spacedBy(TvMetrics.CardGap)) {
                                repeat(ResultColumns) { HaloSkeleton(Modifier.size(ResultPosterWidth, ResultPosterWidth * 1.5f).clip(RoundedCornerShape(12.dp))) }
                            }
                        }
                        view.noAddons -> item(key = "no-addons") {
                            SearchMessage(
                                "None of your addons can search. Add one with a search catalog in Add-ons.",
                                action = "Open Add-ons" to navigation.openAddons,
                                actionModifier = Modifier.rememberFocus(memory, "settings"),
                            )
                        }
                        view.addonsUnreachable -> item(key = "unreachable") {
                            SearchMessage(
                                "Could not reach your addons.",
                                action = "Try again" to { attempt += 1 },
                                actionModifier = Modifier.rememberFocus(memory, "retry"),
                            )
                        }
                        view.nothingFound -> item(key = "nothing") { SearchMessage("Nothing found for “${view.revealedQuery}”.") }
                        view.filteredEmpty -> item(key = "filtered") { SearchMessage("No ${filter.label.lowercase()} found for “${view.revealedQuery}”.") }
                    }
                    view.topMatch?.let { top ->
                        item(key = "top") {
                            TopMatch(
                                top,
                                inLibrary = "${top.type}:${top.id}" in savedIds,
                                onClick = { openTitle(top) },
                                onMenu = { menus.openPoster(top) },
                                modifier = Modifier.rememberFocus(memory, "top"),
                            )
                        }
                    }
                    if (view.people.isNotEmpty()) {
                        item(key = "people") {
                            TvRow(title = "People", startPadding = 0.dp, modifier = Modifier.centeredIn(ColumnWidth)) {
                                items(view.people, key = { it.tmdbId }) { person ->
                                    PersonCard(person, onClick = { openPerson(person) }, modifier = Modifier.rememberFocus(memory, "person/${person.tmdbId}"))
                                }
                            }
                        }
                    }
                    if (view.library.isNotEmpty()) {
                        item(key = "library") { TitlesRow("In your library", view.library, filter == SearchFilter.All, memory, menus, ::openTitle) }
                    }
                    if (view.results.isNotEmpty()) {
                        item(key = "results-title") {
                            Box(Modifier.centeredIn(ColumnWidth)) {
                                Text(
                                    when (filter) {
                                        SearchFilter.All -> "Movies and series"
                                        SearchFilter.Movies -> "Movies"
                                        SearchFilter.Series -> "Series"
                                    },
                                    style = TvType.Heading,
                                )
                            }
                        }
                        items(view.results.chunked(ResultColumns), key = { row -> row.joinToString { "${it.type}:${it.id}" } }) { row ->
                            // A short last row starts at the column's left edge, as a grid's does.
                            Row(Modifier.centeredIn(ColumnWidth), horizontalArrangement = Arrangement.spacedBy(TvMetrics.CardGap)) {
                                row.forEach { title ->
                                    TvPosterCard(
                                        title = title.name,
                                        type = title.type,
                                        posterUrl = title.poster,
                                        fallbackUrl = metahubPosterUrl(title.id),
                                        subtitle = title.releaseInfo,
                                        width = ResultPosterWidth,
                                        // Under Movies or Series every card is of that kind.
                                        showKind = filter == SearchFilter.All,
                                        onClick = { openTitle(title) },
                                        onMenu = { menus.openPoster(title) },
                                        modifier = Modifier.rememberFocus(memory, "result/${title.type}:${title.id}"),
                                    )
                                }
                            }
                        }
                    }
                }
            }
        }
        removing?.let { past ->
            TvConfirmDialog(
                title = "Remove “$past” from recent searches?",
                message = null,
                confirmLabel = "Remove",
                onConfirm = {
                    graph.searchHistory.remove(past)
                    removing = null
                },
                onDismiss = { removing = null },
                destructive = true,
            )
        }
    }
}

/** This width, centred in whatever width the parent gives. */
private fun Modifier.centeredIn(width: Dp): Modifier = fillMaxWidth().wrapContentWidth(Alignment.CenterHorizontally).width(width)

/** The recent searches, centred: a heading, then the past searches and Clear on one line (wrapping if they must). */
@Composable
private fun RecentSearches(terms: List<String>, onSearch: (String) -> Unit, onRemove: (String) -> Unit, onClear: () -> Unit, memory: TvFocusMemory) {
    Column(Modifier.centeredIn(ColumnWidth), horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(16.dp)) {
        Column(horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(6.dp)) {
            Text("Recent searches", style = TvType.Heading)
            Text("Hold select on one to remove it", style = TvType.Caption)
        }
        FlowRow(
            horizontalArrangement = Arrangement.spacedBy(12.dp, Alignment.CenterHorizontally),
            verticalArrangement = Arrangement.spacedBy(12.dp),
        ) {
            terms.forEach { past ->
                TvButton(
                    past,
                    onClick = { onSearch(past) },
                    onMenu = { onRemove(past) },
                    style = TvButtonStyle.Secondary,
                    modifier = Modifier.rememberFocus(memory, "recent/$past"),
                )
            }
            TvButton("Clear", onClick = onClear, style = TvButtonStyle.Danger)
        }
    }
}

/** A message in place of results, centred in the column, with at most one action. */
@Composable
private fun SearchMessage(message: String, action: Pair<String, () -> Unit>? = null, actionModifier: Modifier = Modifier) {
    Column(Modifier.centeredIn(ColumnWidth).padding(top = 24.dp), horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(16.dp)) {
        Text(message, style = TvType.Body, textAlign = TextAlign.Center)
        action?.let { (label, run) -> TvButton(label, onClick = run, modifier = actionModifier) }
    }
}

@Composable
private fun Chip(label: String, onClick: () -> Unit, modifier: Modifier = Modifier, selected: Boolean = false) {
    TvSurface(
        onClick = onClick,
        modifier = modifier.height(40.dp).semantics { contentDescription = label },
        cornerRadius = 20.dp,
        colors = if (selected) TvSurfaceColors(HaloColors.Text, HaloColors.Primary) else TvSurfaceColors(HaloColors.FieldFill, HaloColors.SurfaceHigh),
        contentAlignment = Alignment.Center,
    ) {
        Text(
            label,
            color = if (selected) HaloColors.OnPrimary else HaloColors.TextMeta,
            fontSize = 15.sp,
            fontWeight = FontWeight.SemiBold,
            maxLines = 1,
            modifier = Modifier.padding(horizontal = 18.dp),
        )
    }
}

/** What the field accepts, as a legend under the recent searches; nothing in it takes focus. */
@Composable
private fun SearchHints(people: Boolean, lookup: Boolean, magnets: Boolean) {
    Column(Modifier.centeredIn(ColumnWidth).padding(top = 32.dp), horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(24.dp)) {
        Text("You can search anything…", style = TvType.Body)
        // Each hint an equal share of the field's width, its label on one line.
        Row(Modifier.fillMaxWidth()) {
            Hint(HaloIcons.Film, "Movies & Series")
            if (people) Hint(HaloIcons.Person, "Cast & Crew")
            // Links are typed rarely on a TV, but an id or address still opens.
            Hint(HaloIcons.Link, if (magnets) "HTTP & Magnet Links" else "HTTP Links")
            Hint(HaloIcons.IdCard, if (lookup) "IMDb / TVDB Links" else "IMDb Links")
        }
    }
}

@Composable
private fun RowScope.Hint(glyph: ImageVector, label: String) {
    Column(Modifier.weight(1f), horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(10.dp)) {
        Icon(glyph, contentDescription = null, tint = HaloColors.TextDim, modifier = Modifier.size(32.dp))
        Text(label, style = TvType.Caption, textAlign = TextAlign.Center, maxLines = 1)
    }
}

@Composable
private fun TopMatch(meta: MetaPreview, inLibrary: Boolean, onClick: () -> Unit, onMenu: () -> Unit, modifier: Modifier = Modifier) {
    Column(Modifier.centeredIn(ColumnWidth), verticalArrangement = Arrangement.spacedBy(10.dp)) {
        Text("TOP RESULT", style = TvType.Overline)
        TvSurface(
            onClick = onClick,
            onMenu = onMenu,
            modifier = modifier.fillMaxWidth().height(132.dp).semantics { contentDescription = meta.name },
            cornerRadius = 16.dp,
            focusScale = 1.03f,
        ) {
            Row(Modifier.fillMaxSize().padding(12.dp), horizontalArrangement = Arrangement.spacedBy(18.dp), verticalAlignment = Alignment.CenterVertically) {
                HaloAsyncImage(
                    url = meta.poster,
                    fallbackUrl = metahubPosterUrl(meta.id),
                    contentDescription = null,
                    modifier = Modifier.size(72.dp, 108.dp).clip(RoundedCornerShape(8.dp)),
                )
                Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    Text(if (meta.type == SeriesType) "SERIES" else "MOVIE", style = TvType.Overline)
                    Text(meta.name, style = TvType.Title.copy(fontSize = 24.sp, lineHeight = 30.sp), maxLines = 1, overflow = TextOverflow.Ellipsis)
                    TvMetaLine(meta, extra = if (inLibrary) listOf("In library") else emptyList())
                }
            }
        }
    }
}

@Composable
private fun PersonCard(person: PersonSummary, onClick: () -> Unit, modifier: Modifier = Modifier) {
    Column(Modifier.width(112.dp), horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(8.dp)) {
        TvSurface(
            onClick = onClick,
            modifier = modifier.size(96.dp).semantics { contentDescription = person.name },
            cornerRadius = 48.dp,
            contentAlignment = Alignment.Center,
        ) {
            HaloAsyncImage(
                url = person.photo,
                contentDescription = null,
                modifier = Modifier.fillMaxSize().clip(CircleShape),
                placeholder = {
                    Text(
                        person.name.split(' ').mapNotNull { it.firstOrNull()?.uppercase() }.take(2).joinToString(""),
                        color = HaloColors.TextMeta,
                        fontSize = 24.sp,
                        fontWeight = FontWeight.Bold,
                        modifier = Modifier.align(Alignment.Center),
                    )
                },
            )
        }
        Text(person.name, color = HaloColors.Text, fontSize = 14.sp, fontWeight = FontWeight.SemiBold, maxLines = 2, textAlign = TextAlign.Center)
    }
}

@Composable
private fun TitlesRow(title: String, titles: List<MetaPreview>, showKind: Boolean, memory: TvFocusMemory, menus: TitleMenus, onOpen: (MetaPreview) -> Unit) {
    TvRow(title = title, startPadding = 0.dp, modifier = Modifier.centeredIn(ColumnWidth)) {
        items(titles, key = { "${it.type}:${it.id}" }) { meta ->
            TvPosterCard(
                title = meta.name,
                type = meta.type,
                posterUrl = meta.poster,
                fallbackUrl = metahubPosterUrl(meta.id),
                width = ResultPosterWidth,
                showKind = showKind,
                onClick = { onOpen(meta) },
                onMenu = { menus.openPoster(meta) },
                modifier = Modifier.rememberFocus(memory, "lib/${meta.type}:${meta.id}"),
            )
        }
    }
}
