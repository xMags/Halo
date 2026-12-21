package com.lastprojects.halo.tv.browse

import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Shadow
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.sp
import com.lastprojects.halo.tv.kit.TvSurface
import com.lastprojects.halo.screens.TitleArt
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.core.animateDpAsState
import androidx.compose.animation.core.snap
import androidx.compose.animation.core.tween
import androidx.compose.animation.Crossfade
import androidx.compose.foundation.background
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
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.foundation.lazy.LazyListState
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.Text
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.derivedStateOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.layout.layout
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.Dp
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import com.lastprojects.halo.api.MetaCard
import com.lastprojects.halo.api.playableFromPreview
import com.lastprojects.halo.browse.catalogExtra
import com.lastprojects.halo.browse.CatalogPageSource
import com.lastprojects.halo.browse.catalogRows
import com.lastprojects.halo.browse.featuredRow
import com.lastprojects.halo.browse.CatalogRowSpec
import com.lastprojects.halo.browse.ContinueEntry
import com.lastprojects.halo.browse.homeShelves
import com.lastprojects.halo.browse.HomeShelves
import com.lastprojects.halo.browse.isStandInPosterLink
import com.lastprojects.halo.cache.QueryState
import com.lastprojects.halo.screens.episodeTagOf
import com.lastprojects.halo.screens.lookup
import com.lastprojects.halo.screens.LookUpNextEpisodes
import com.lastprojects.halo.screens.MetaRef
import com.lastprojects.halo.screens.rememberNextEpisodeAnswers
import com.lastprojects.halo.screens.resumeRoute
import com.lastprojects.halo.screens.ShelfPaging
import com.lastprojects.halo.screens.ShelfSnapshot
import com.lastprojects.halo.screens.timeLeft
import com.lastprojects.halo.screens.TitleMenus
import com.lastprojects.halo.SessionGraph
import com.lastprojects.halo.sync.LibraryRepository
import com.lastprojects.halo.tv.kit.defaultFocus
import com.lastprojects.halo.tv.kit.rememberFocus
import com.lastprojects.halo.tv.kit.rememberTvFocusMemory
import com.lastprojects.halo.tv.kit.TvButton
import com.lastprojects.halo.tv.kit.TvButtonStyle
import com.lastprojects.halo.tv.kit.TvFocusMemory
import com.lastprojects.halo.tv.kit.TvMetrics
import com.lastprojects.halo.tv.kit.TvPosterCard
import com.lastprojects.halo.tv.kit.TvRow
import com.lastprojects.halo.tv.kit.tvRowHeadingRoom
import com.lastprojects.halo.tv.kit.TvType
import com.lastprojects.halo.tv.kit.TvWideCard
import com.lastprojects.halo.ui.HaloAsyncImage
import com.lastprojects.halo.ui.HaloColors
import com.lastprojects.halo.ui.HaloIcons
import com.lastprojects.halo.ui.metahubPosterUrl

/**
 * A fixed height read while laying out, so an animated one moves the layout
 * without composing anything again. Capped to what the parent allows.
 */
private fun Modifier.heightOf(height: () -> Dp): Modifier = layout { measurable, constraints ->
    val wanted = height().roundToPx().coerceAtLeast(0)
    val px = if (constraints.hasBoundedHeight) wanted.coerceAtMost(constraints.maxHeight) else wanted
    val placeable = measurable.measure(constraints.copy(minHeight = px, maxHeight = px))
    layout(placeable.width, px) { placeable.place(0, 0) }
}

/** What the hero shows: a title, and the video to resume when it came from Continue watching. */
private data class HeroTitle(val meta: MetaCard, val resume: ContinueEntry? = null)

private val HomePosterWidth = 112.dp
private val HeroHeight = 270.dp
private val HeroTextWidth = 470.dp

/** The hero once the rows are scrolled: its title, facts and description, without the buttons. */
private val HeroCompactHeight = 200.dp

/** The hero's title line: the logo's box, and the name's when there is none, so neither moves the lines below. */
private val HeroTitleHeight = 56.dp
private val HeroLogoMaxWidth = 320.dp

/**
 * TV Home: a hero for the focused title at the top, then the personal rows
 * (Continue watching, Recently watched, My library) and one row per catalog.
 * The hero follows the focused card after a short pause, and returns to the
 * featured titles when focus moves back up onto it; its buttons act on
 * whatever it shows. It is full size only while the rows are at their top
 * (the hero's buttons or the first row have focus); further down it keeps
 * just its title and facts, which leaves room for a poster row with its
 * heading and captions. Built on the same row and shelf rules as the phone
 * ([catalogRows], [homeShelves]).
 */
@Composable
internal fun TvHomeScreen(graph: SessionGraph, navigation: TvBrowseNavigation, menus: TitleMenus) {
    val memory = rememberTvFocusMemory()
    var retry by remember { mutableIntStateOf(0) }
    val addons by remember(graph, retry) { graph.addons.observeEffective() }.collectAsState(QueryState())
    // A failed load stays on screen until one succeeds. The query drops its
    // error each time a fetch starts (another part of the screen subscribing
    // starts one), and showing the loading rows meanwhile would take the
    // Try again button away from under the remote's focus.
    var addonsFailed by remember(graph) { mutableStateOf(false) }
    LaunchedEffect(addons) {
        if (addons.value != null) addonsFailed = false else if (addons.error != null) addonsFailed = true
    }
    val watchStates by remember(graph) { graph.watchStates.observe() }.collectAsState(QueryState())
    val library by remember(graph) { graph.library.observe() }.collectAsState(QueryState())
    val settings by remember(graph) { graph.settings.observe() }.collectAsState(QueryState())
    val settingsReady = settings.value != null || settings.error != null
    val catalogLanguage = settings.value?.catalogLanguage

    // Every kind together, as on the desktop's Home: Search and Library are
    // where a list narrows to movies or series.
    val rows = remember(addons.value) { catalogRows(addons.value.orEmpty()) }
    val personalReady = (watchStates.value != null || watchStates.error != null) &&
        (library.value != null || library.error != null)
    // A finished series moves on to its next episode once that is looked up.
    val nextEpisodes = rememberNextEpisodeAnswers(graph)
    val known = nextEpisodes.toMap()
    val shelves = remember(watchStates.value, library.value, known) {
        homeShelves(watchStates.value, library.value, null, nextEpisodes::lookup)
    }
    LookUpNextEpisodes(graph, nextEpisodes, shelves.nextEpisodeRequests)

    // Until a card has focus, the hero takes turns through the lead titles of
    // Cinemeta's popular row (see [featuredRow]), wide art first, as the
    // phone's featured banner does. Continue watching has its own row below,
    // so it leads only when there is no Cinemeta row to feature.
    val lead = remember(addons.value, rows) { featuredRow(addons.value.orEmpty(), rows) }
    val leadCatalog by remember(graph, lead?.key) {
        graph.browse.catalog(
            addonId = lead?.addonId.orEmpty(),
            type = lead?.type.orEmpty(),
            catalogId = lead?.catalogId.orEmpty(),
            enabled = lead != null,
        )
    }.collectAsState(QueryState())
    val featured = remember(leadCatalog.value) {
        leadCatalog.value.orEmpty().sortedBy { it.background.isNullOrBlank() }.take(FeaturedCount)
    }
    // Still loading the lead catalog: show nothing rather than a fallback
    // that the featured titles would replace a moment later.
    val featuredSettled = lead == null || leadCatalog.value != null || leadCatalog.error != null
    var featuredIndex by remember(featured) { mutableIntStateOf(0) }
    var focusedTitle by remember { mutableStateOf<HeroTitle?>(null) }
    var hero by remember { mutableStateOf<HeroTitle?>(null) }
    // A short pause, so moving across a row does not flicker the hero. Coming
    // down from the banner there is no pause: the banner's buttons would stay
    // on screen for it and then go.
    LaunchedEffect(focusedTitle) {
        val next = focusedTitle ?: return@LaunchedEffect
        if (hero != null) delay(HeroFollowMs)
        hero = next
    }
    // The featured titles take turns until a card takes the hero over.
    if (hero == null && featured.size > 1) {
        LaunchedEffect(featured, featuredIndex) {
            delay(FeaturedDwellMs)
            featuredIndex = (featuredIndex + 1) % featured.size
        }
    }
    val shown = hero
        ?: featured.getOrNull(featuredIndex)?.let { HeroTitle(it) }
        ?: shelves.continueWatching.firstOrNull()?.takeIf { featuredSettled }?.let { HeroTitle(it.meta, it) }
    val featuredPosition = if (hero == null && featured.size > 1) featuredIndex to featured.size else null

    // At the top of the rows the hero is full size, with its buttons there for
    // the remote to reach from the first row; anywhere lower it keeps the
    // description but drops the buttons, which the remote cannot reach from there.
    // Focusing the first row always scrolls the list back to its top, so the
    // scroll position alone decides this.
    val listState = rememberLazyListState()
    val expanded by remember(listState) { derivedStateOf { !listState.canScrollBackward } }
    // The buttons belong to the banner: while a card holds the hero it describes
    // that card, and its own select and menu are the actions, so the hero is
    // as short as below the first row. The buttons stay laid out unseen, so Up
    // from the first row still lands on them and brings the banner back.
    val bannerShown = hero == null
    val fullHero = expanded && bannerShown
    // Read only while laying out (heightOf, offset), never while composing:
    // read here, every frame of the resize would compose the whole screen again.
    val heroHeight = animateDpAsState(
        targetValue = if (fullHero) HeroHeight else HeroCompactHeight,
        animationSpec = tween(HeroResizeMs),
        label = "tv-hero-height",
    )

    Box(Modifier.fillMaxSize()) {
        shown?.let { HeroBackdrop(graph, it.meta) { heroHeight.value } }
        Column(Modifier.fillMaxSize()) {
            Box(
                Modifier
                    .fillMaxWidth()
                    .heightOf { heroHeight.value }
                    .clipToBounds()
                    // Back above the rows, the hero is the featured banner
                    // again: a card only holds it while a card has focus.
                    // Clearing the focused title also drops a follow that
                    // was still waiting out its pause.
                    .onFocusChanged { state ->
                        if (!state.hasFocus) return@onFocusChanged
                        focusedTitle = null
                        hero = null
                    },
            ) {
                shown?.let { title ->
                    HeroInfo(
                        graph = graph,
                        title = title,
                        expanded = expanded,
                        bannerShown = bannerShown,
                        featured = featuredPosition != null,
                        memory = memory,
                        inLibrary = library.value.orEmpty().any {
                            it.id == LibraryRepository.itemId(title.meta.type, title.meta.id) && !it.isRemoved
                        },
                        navigation = navigation,
                    )
                }
                // Centred across the page under the banner, not in its text column.
                if (bannerShown && featuredPosition != null) {
                    Box(
                        Modifier
                            .align(Alignment.BottomCenter)
                            .fillMaxWidth()
                            .padding(start = TvMetrics.ContentStart, end = TvMetrics.SideMargin, bottom = 10.dp),
                        contentAlignment = Alignment.Center,
                    ) {
                        FeaturedDots(featuredPosition.first, featuredPosition.second)
                    }
                }
            }
            when {
                addons.value == null && (addons.error != null || addonsFailed) -> TvBodyMessage(
                    "Could not reach your Halo server.",
                    retryModifier = Modifier.defaultFocus(memory, "retry"),
                    onRetry = { retry += 1 },
                )
                // The personal rows sit above the catalogs, so all of them wait
                // for history and library: a list that showed the catalogs
                // first would keep its place on them when the rows above arrive.
                addons.value == null || !personalReady -> TvSkeletonRow(6, HomePosterWidth, HomePosterWidth * 1.5f)
                rows.isEmpty() && shelves.continueWatching.isEmpty() -> TvBodyMessage(
                    "No catalogs to show. Add an addon that publishes them, such as Cinemeta, in Add-ons.",
                    retryModifier = Modifier.defaultFocus(memory, "addons"),
                    onRetry = navigation.openAddons,
                    actionLabel = "Open Add-ons",
                )
                else -> HomeRows(
                    graph = graph,
                    listState = listState,
                    rows = rows,
                    shelves = shelves,
                    catalogLanguage = catalogLanguage,
                    settingsReady = settingsReady,
                    memory = memory,
                    menus = menus,
                    navigation = navigation,
                    onFocusTitle = { focusedTitle = it },
                    libraryCount = library.value.orEmpty().count { !it.isRemoved },
                )
            }
        }
    }
}

@Composable
private fun HeroBackdrop(graph: SessionGraph, meta: MetaCard, heroHeight: () -> Dp) {
    val full by remember(graph, meta.type, meta.id) { graph.browse.meta(meta.type, meta.id) }.collectAsState(QueryState())
    val art = (full.value?.background ?: meta.background ?: full.value?.poster ?: meta.poster)?.takeUnless(::isStandInPosterLink)
    Box(Modifier.fillMaxWidth().heightOf { heroHeight() + 60.dp }) {
        Crossfade(targetState = art, animationSpec = tween(400), label = "tv-hero-art") { url ->
            Row(Modifier.fillMaxSize()) {
                Box(Modifier.weight(0.38f))
                // The picture melts into the page from its left edge, which
                // otherwise shows as a straight line through the hero.
                Box(Modifier.weight(0.62f).fillMaxHeight()) {
                    HaloAsyncImage(
                        url = url,
                        contentDescription = null,
                        modifier = Modifier.fillMaxSize(),
                        contentScale = ContentScale.Crop,
                        alignment = Alignment.TopCenter,
                    )
                    Box(
                        Modifier.fillMaxSize().background(
                            Brush.horizontalGradient(
                                0f to HaloColors.Background,
                                0.2f to HaloColors.Background.copy(alpha = 0.7f),
                                0.5f to HaloColors.Background.copy(alpha = 0f),
                            ),
                        ),
                    )
                }
            }
        }
        Box(
            Modifier.fillMaxSize().background(
                Brush.horizontalGradient(
                    0f to HaloColors.Background,
                    0.4f to HaloColors.Background.copy(alpha = 0.92f),
                    0.72f to HaloColors.Background.copy(alpha = 0.25f),
                    1f to HaloColors.Background.copy(alpha = 0.1f),
                ),
            ),
        )
        Box(
            Modifier.fillMaxSize().background(
                Brush.verticalGradient(0.5f to HaloColors.Background.copy(alpha = 0f), 1f to HaloColors.Background),
            ),
        )
    }
}

@Composable
private fun HeroInfo(
    graph: SessionGraph,
    title: HeroTitle,
    expanded: Boolean,
    /** The hero shows the banner, not the focused card: its buttons are seen. */
    bannerShown: Boolean,
    /** One of the featured titles taking turns, not a focused card. */
    featured: Boolean,
    memory: TvFocusMemory,
    inLibrary: Boolean,
    navigation: TvBrowseNavigation,
) {
    val meta = title.meta
    val full by remember(graph, meta.type, meta.id) { graph.browse.meta(meta.type, meta.id) }.collectAsState(QueryState())
    val card: MetaCard = full.value?.takeIf { it.id == meta.id } ?: meta
    val resume = title.resume
    val kind = if (meta.type == SeriesType) "SERIES" else "MOVIE"
    val overline = when {
        resume?.upNext == true -> "$kind · UP NEXT"
        resume != null -> "$kind · CONTINUE WATCHING"
        featured -> "FEATURED"
        else -> kind
    }

    Column(
        Modifier
            .padding(start = TvMetrics.ContentStart, top = TvMetrics.VerticalMargin, end = TvMetrics.SideMargin)
            .width(HeroTextWidth),
        verticalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text(overline, style = TvType.Overline)
        // The title's logo, as Halo Desktop's hero and the title page show it.
        Box(Modifier.height(HeroTitleHeight), contentAlignment = Alignment.BottomStart) {
            TitleArt(
                name = card.name,
                logo = card.logo,
                logoMaxWidth = HeroLogoMaxWidth,
                logoMaxHeight = HeroTitleHeight,
                logoPending = card.logo.isNullOrBlank() && full.value == null && full.error == null,
            ) {
                Text(card.name, style = TvType.Hero, maxLines = 1, overflow = TextOverflow.Ellipsis)
            }
        }
        TvMetaLine(card)
        Text(
            card.description.orEmpty(),
            style = TvType.Body.copy(fontSize = TvType.Meta.fontSize, lineHeight = TvType.Meta.lineHeight),
            maxLines = 2,
            overflow = TextOverflow.Ellipsis,
        )
        AnimatedVisibility(visible = expanded, label = "tv-hero-actions") {
            // Gone at once when a card takes the hero, so they never show for the card;
            // back with a fade when the banner returns.
            val actionsAlpha by animateFloatAsState(
                targetValue = if (bannerShown) 1f else 0f,
                animationSpec = if (bannerShown) tween(HeroResizeMs) else snap(),
                label = "tv-hero-actions-alpha",
            )
            Box(Modifier.alpha(actionsAlpha)) {
                HeroActions(graph, title, card, memory, inLibrary, navigation)
            }
        }
    }
}

/** Which featured title is showing: the current one is a longer, brighter dash. */
@Composable
private fun FeaturedDots(index: Int, count: Int) {
    Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
        repeat(count) { i ->
            val current = i == index
            val width by animateDpAsState(if (current) 18.dp else 6.dp, tween(HeroResizeMs), label = "tv-featured-dot")
            Box(
                Modifier
                    .size(width, 6.dp)
                    .background(if (current) HaloColors.Text else HaloColors.TextMeta.copy(alpha = 0.5f), CircleShape),
            )
        }
    }
}

/** The full hero's buttons, which the hero leaves out below the first row. */
@Composable
private fun HeroActions(
    graph: SessionGraph,
    title: HeroTitle,
    card: MetaCard,
    memory: TvFocusMemory,
    inLibrary: Boolean,
    navigation: TvBrowseNavigation,
) {
    val meta = title.meta
    val resume = title.resume
    val tag = resume?.let { episodeTagOf(it.videoId, meta.id) }?.let(::episodeLabel)
    val scope = rememberCoroutineScope()
    Column {
        Row(Modifier.padding(top = 8.dp), horizontalArrangement = Arrangement.spacedBy(16.dp)) {
            val (label, action) = when {
                // The next episode of a finished one was never started: it plays.
                resume != null -> (if (resume.upNext) "Play" else "Resume").let { verb -> if (tag != null) "$verb $tag" else verb } to {
                    navigation.openSources(resumeRoute(meta.type, meta.id, resume.videoId, meta.name, meta.poster))
                }
                meta.type == MovieType && card.playableFromPreview -> "Play" to { navigation.playMovie(card) }
                meta.type == MovieType -> "Play" to { navigation.openDetail(MetaRef(meta.type, meta.id)) }
                else -> "Episodes" to { navigation.openDetail(MetaRef(meta.type, meta.id)) }
            }
            TvButton(
                label,
                onClick = action,
                icon = HaloIcons.Play,
                style = TvButtonStyle.Primary,
                modifier = Modifier.defaultFocus(memory, "hero-play"),
            )
            TvButton("Details", onClick = { navigation.openDetail(MetaRef(meta.type, meta.id)) }, modifier = Modifier.rememberFocus(memory, "hero-details"))
            TvButton(
                if (inLibrary) "In library" else "Add to library",
                icon = if (inLibrary) HaloIcons.Check else HaloIcons.Star,
                onClick = {
                    scope.launch {
                        // A rejected write marks the cache stale, which corrects the button.
                        runCatching {
                            if (inLibrary) graph.library.remove(LibraryRepository.itemId(card.type, card.id)) else graph.library.add(card)
                        }
                    }
                },
                modifier = Modifier.rememberFocus(memory, "hero-library"),
            )
        }
    }
}

@Composable
private fun HomeRows(
    graph: SessionGraph,
    listState: LazyListState,
    rows: List<CatalogRowSpec>,
    shelves: HomeShelves,
    catalogLanguage: String?,
    settingsReady: Boolean,
    memory: TvFocusMemory,
    menus: TitleMenus,
    navigation: TvBrowseNavigation,
    onFocusTitle: (HeroTitle) -> Unit,
    libraryCount: Int,
) {
    // Every focused row moves to the top, its card just below its heading, so
    // nothing of the row before (its posters, its captions) shows under the
    // hero. Focus within a row leaves it where it is: the card is already there.
    // Each row holds what fills the screen and a card or two past its edge,
    // then See all: on any screen size the end of a row is a short way off.
    BoxWithConstraints {
    val posterLimit = rowLimit(maxWidth, HomePosterWidth)
    val wideLimit = rowLimit(maxWidth, TvMetrics.WideCardWidth)
    ProvideVerticalPivot(pivot = tvRowHeadingRoom(), stayWhenVisible = false) {
        LazyColumn(
            state = listState,
            modifier = Modifier.fillMaxSize(),
            contentPadding = PaddingValues(bottom = TvMetrics.VerticalMargin + 80.dp),
            verticalArrangement = Arrangement.spacedBy(TvMetrics.RowGap),
        ) {
            if (shelves.continueWatching.isNotEmpty()) {
                item(key = "continue") {
                    TvRow(title = "Continue watching") {
                        items(shelves.continueWatching.take(wideLimit), key = { it.itemId }) { entry ->
                            ContinueCard(
                                graph = graph,
                                entry = entry,
                                modifier = Modifier.rememberFocus(memory, "continue/${entry.itemId}"),
                                onClick = {
                                    navigation.openSources(
                                        resumeRoute(entry.meta.type, entry.meta.id, entry.videoId, entry.meta.name, entry.meta.poster),
                                    )
                                },
                                onMenu = { menus.openContinue(entry) },
                                onFocus = { onFocusTitle(HeroTitle(entry.meta, entry)) },
                            )
                        }
                        item(key = "see-all") {
                            TvSeeAllCard(
                                onClick = {
                                    navigation.openShelf(ShelfSnapshot("Continue watching", null, shelves.continueWatching.map { it.meta }))
                                },
                                width = TvMetrics.WideCardWidth,
                                height = TvMetrics.WideCardHeight,
                            )
                        }
                    }
                }
            }
            if (shelves.recentlyWatched.isNotEmpty()) {
                item(key = "recent") {
                    PosterRow(
                        key = "recent",
                        title = "Recently watched",
                        metas = shelves.recentlyWatched,
                        memory = memory,
                        menus = menus,
                        navigation = navigation,
                        onFocusTitle = onFocusTitle,
                        limit = posterLimit,
                        onSeeAll = { navigation.openLibrary(true) },
                    )
                }
            }
            if (shelves.library.isNotEmpty()) {
                item(key = "library") {
                    PosterRow(
                        key = "library",
                        title = "My library · $libraryCount",
                        metas = shelves.library,
                        memory = memory,
                        menus = menus,
                        navigation = navigation,
                        onFocusTitle = onFocusTitle,
                        limit = posterLimit,
                        onSeeAll = { navigation.openLibrary(false) },
                    )
                }
            }
            items(rows, key = { it.key }) { spec ->
                CatalogRow(
                    graph = graph,
                    spec = spec,
                    catalogLanguage = catalogLanguage,
                    ready = spec.languageChoices == null || settingsReady,
                    memory = memory,
                    menus = menus,
                    navigation = navigation,
                    onFocusTitle = onFocusTitle,
                    limit = posterLimit,
                )
            }
        }
    }
    }
}

@Composable
private fun CatalogRow(
    graph: SessionGraph,
    spec: CatalogRowSpec,
    catalogLanguage: String?,
    ready: Boolean,
    memory: TvFocusMemory,
    menus: TitleMenus,
    navigation: TvBrowseNavigation,
    onFocusTitle: (HeroTitle) -> Unit,
    limit: Int,
) {
    val extra = remember(spec, catalogLanguage) { catalogExtra(spec.languageChoices, catalogLanguage) }
    val state by remember(graph, spec.key, extra, ready) {
        graph.browse.catalogPage(spec.addonId, spec.type, spec.catalogId, enabled = ready, extra = extra)
    }.collectAsState(QueryState())
    val page = state.value
    // A catalog that fails or comes back empty leaves Home, as on the phone.
    if (page == null && state.error != null) return
    if (page != null && page.metas.isEmpty()) return
    if (page == null) {
        Column(verticalArrangement = Arrangement.spacedBy(14.dp)) {
            Text(spec.title, style = TvType.Heading, modifier = Modifier.padding(start = TvMetrics.ContentStart))
            TvSkeletonRow(7, HomePosterWidth, HomePosterWidth * 1.5f)
        }
        return
    }
    PosterRow(
        key = spec.key,
        title = spec.title,
        metas = page.metas,
        memory = memory,
        menus = menus,
        navigation = navigation,
        onFocusTitle = onFocusTitle,
        limit = limit,
        onSeeAll = {
            // A catalog that pages carries where its next page starts, so the
            // grid can go on past what the row holds.
            val paging = page.takeIf { spec.supportsSkip }?.let {
                ShelfPaging(CatalogPageSource(spec.addonId, spec.type, spec.catalogId, extra), it.receivedCount)
            }
            navigation.openShelf(ShelfSnapshot(spec.title, spec.source, page.metas, paging))
        },
    )
}

@Composable
private fun PosterRow(
    key: String,
    title: String,
    metas: List<MetaCard>,
    memory: TvFocusMemory,
    menus: TitleMenus,
    navigation: TvBrowseNavigation,
    onFocusTitle: (HeroTitle) -> Unit,
    /** Cards before See all ([rowLimit]). */
    limit: Int,
    onSeeAll: () -> Unit,
) {
    TvRow(title = title) {
        // Short enough that See all is a few presses away; it opens the rest.
        items(metas.take(limit), key = { "${it.type}:${it.id}" }) { meta ->
            TvPosterCard(
                title = meta.name,
                type = meta.type,
                posterUrl = meta.poster,
                fallbackUrl = metahubPosterUrl(meta.id),
                width = HomePosterWidth,
                onClick = { navigation.openDetail(MetaRef(meta.type, meta.id)) },
                onMenu = { menus.openPoster(meta) },
                onFocusChange = { if (it) onFocusTitle(HeroTitle(meta)) },
                modifier = Modifier.rememberFocus(memory, "$key/${meta.type}:${meta.id}"),
            )
        }
        item(key = "see-all") {
            TvSeeAllCard(onClick = onSeeAll, width = HomePosterWidth, height = HomePosterWidth * 1.5f)
        }
    }
}

@Composable
private fun ContinueCard(
    graph: SessionGraph,
    entry: ContinueEntry,
    onClick: () -> Unit,
    onMenu: () -> Unit,
    onFocus: () -> Unit,
    modifier: Modifier = Modifier,
) {
    // The full record names the episode's still; the card shows the show's own
    // wide art until it arrives, and its poster when there is neither.
    val metaState by remember(graph, entry.meta.type, entry.meta.id) {
        graph.browse.meta(type = entry.meta.type, metaId = entry.meta.id)
    }.collectAsState(QueryState())
    val meta = metaState.value
    val still = meta?.videos?.firstOrNull { it.id == entry.videoId }?.thumbnail
        ?: (meta?.background ?: entry.meta.background ?: meta?.poster ?: entry.meta.poster)?.takeUnless(::isStandInPosterLink)
    val episode = episodeTagOf(entry.videoId, entry.meta.id)?.let(::episodeLabel)
    val left = if (entry.upNext) "Up next" else "${timeLeft(0.0, entry.remainingSec).lowercase()} left"

    // As Halo Desktop draws it: the still with the title's logo at its foot on
    // the left and the time left on the right over a dark fade, the episode in
    // the top corner, the progress as a thin line along the bottom edge, and
    // only the name under the card, so every card in the row is one height.
    Column(modifier.width(TvMetrics.WideCardWidth), verticalArrangement = Arrangement.spacedBy(8.dp)) {
        TvSurface(
            onClick = onClick,
            onMenu = onMenu,
            modifier = Modifier
                .size(TvMetrics.WideCardWidth, TvMetrics.WideCardHeight)
                .semantics { contentDescription = listOfNotNull(entry.meta.name, episode, left).joinToString(", ") },
            cornerRadius = ContinueCorner,
            onFocusChange = { if (it) onFocus() },
        ) {
            HaloAsyncImage(url = still, contentDescription = null, modifier = Modifier.fillMaxSize())
            Box(Modifier.fillMaxSize().background(Brush.verticalGradient(0.4f to Color.Transparent, 1f to Color.Black.copy(alpha = 0.66f))))
            if (episode != null) {
                Box(Modifier.fillMaxSize().background(Brush.verticalGradient(0f to Color.Black.copy(alpha = 0.5f), 0.35f to Color.Transparent)))
                Text(
                    episode,
                    style = ContinueLabel,
                    maxLines = 1,
                    modifier = Modifier.align(Alignment.TopStart).padding(start = 14.dp, top = 12.dp, end = 14.dp),
                )
            }
            Row(
                Modifier.align(Alignment.BottomStart).fillMaxWidth().padding(start = 14.dp, end = 14.dp, bottom = 16.dp),
                verticalAlignment = Alignment.Bottom,
                horizontalArrangement = Arrangement.spacedBy(12.dp),
            ) {
                // The logo takes what the time leaves, up to half the card;
                // with no logo the corner stays empty, the name is under the card.
                Box(Modifier.weight(1f)) {
                    TitleArt(
                        name = entry.meta.name,
                        logo = meta?.logo ?: entry.meta.logo,
                        logoMaxWidth = TvMetrics.WideCardWidth / 2,
                        logoMaxHeight = TvMetrics.WideCardHeight * 0.26f,
                        logoPending = meta == null && entry.meta.logo.isNullOrBlank(),
                    ) {}
                }
                Text(left, style = ContinueLabel, maxLines = 1)
            }
            if (entry.progress > 0f) {
                Box(Modifier.align(Alignment.BottomStart).fillMaxWidth().height(3.dp).background(Color.Black.copy(alpha = 0.45f))) {
                    Box(Modifier.fillMaxWidth(entry.progress.coerceIn(0f, 1f)).fillMaxHeight().background(HaloColors.Accent))
                }
            }
        }
        Text(
            entry.meta.name,
            color = HaloColors.Text,
            fontSize = 15.sp,
            fontWeight = FontWeight.SemiBold,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            modifier = Modifier.padding(horizontal = 1.dp),
        )
    }
}

private val ContinueCorner = 10.dp

/** The episode and the time left: white over the picture's fades, with a soft shadow, figures of one width. */
private val ContinueLabel = TextStyle(
    color = Color.White,
    fontSize = 13.sp,
    fontWeight = FontWeight.SemiBold,
    fontFeatureSettings = "tnum",
    shadow = Shadow(color = Color.Black.copy(alpha = 0.45f), offset = Offset(0f, 1f), blurRadius = 2f),
)

private const val HeroFollowMs = 350L
private const val HeroResizeMs = 250
private const val FeaturedCount = 5

/** How long each featured title stays; longer than the phone's, read from across a room. */
private const val FeaturedDwellMs = 8_000L

/** Cards a row holds past those that fit on screen: the one cut by the edge and one more. */
private const val RowCardsPastEdge = 2

/** How many cards of [cardWidth] a Home row holds before See all, for a screen [rowWidth] wide. */
private fun rowLimit(rowWidth: Dp, cardWidth: Dp): Int {
    val fit = ((rowWidth - TvMetrics.ContentStart + TvMetrics.CardGap) / (cardWidth + TvMetrics.CardGap)).toInt()
    return fit.coerceAtLeast(1) + RowCardsPastEdge
}
