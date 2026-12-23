package com.lastprojects.halo.shell

import com.lastprojects.halo.ui.HaloMark
import com.lastprojects.halo.storage.ThemeChoiceStore
import com.lastprojects.halo.ui.AlwaysDark
import androidx.compose.runtime.ReadOnlyComposable
import androidx.compose.animation.AnimatedContentTransitionScope
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.EnterTransition
import androidx.compose.animation.ExitTransition
import androidx.compose.animation.ExperimentalSharedTransitionApi
import androidx.compose.animation.SharedTransitionLayout
import androidx.compose.animation.core.FastOutSlowInEasing
import androidx.compose.animation.core.tween
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideInVertically
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.animation.slideOutVertically
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.WindowInsetsSides
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.navigationBars
import androidx.compose.foundation.layout.only
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.navigation.NavBackStackEntry
import androidx.navigation.NavController
import androidx.navigation.NavDestination
import androidx.navigation.NavDestination.Companion.hasRoute
import androidx.navigation.NavDestination.Companion.hierarchy
import androidx.navigation.NavGraph.Companion.findStartDestination
import androidx.navigation.NavHostController
import androidx.navigation.compose.NavHost
import androidx.navigation.compose.composable
import androidx.navigation.compose.currentBackStackEntryAsState
import androidx.navigation.compose.rememberNavController
import androidx.navigation.toRoute
import com.lastprojects.halo.downloads.DownloadStatus
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.filterNotNull
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.withTimeoutOrNull
import dev.chrisbanes.haze.rememberHazeState
import com.lastprojects.halo.NativePlayerSurface
import com.lastprojects.halo.PlaybackHost
import com.lastprojects.halo.SessionGraph
import com.lastprojects.halo.screens.AccountAvatar
import com.lastprojects.halo.screens.addons.AddonPage
import com.lastprojects.halo.screens.addons.AddonsScreen
import com.lastprojects.halo.screens.DetailScreen
import com.lastprojects.halo.screens.DownloadsScreen
import com.lastprojects.halo.screens.HomeScreen
import com.lastprojects.halo.screens.LibraryScreen
import com.lastprojects.halo.screens.LibraryView
import com.lastprojects.halo.screens.MetaRef
import com.lastprojects.halo.player.PlayerSystemPort
import com.lastprojects.halo.player.VideoFrameSource
import com.lastprojects.halo.screens.player.EpisodeChoice
import com.lastprojects.halo.screens.player.PlayerScreen
import com.lastprojects.halo.screens.PersonScreen
import com.lastprojects.halo.screens.SearchNavigation
import com.lastprojects.halo.screens.SearchScreen
import com.lastprojects.halo.screens.SettingsScreen
import com.lastprojects.halo.screens.ShelfScreen
import com.lastprojects.halo.screens.ShelfSnapshots
import com.lastprojects.halo.screens.StreamsScreen
import com.lastprojects.halo.screens.SourcesRequest
import com.lastprojects.halo.ui.HaloColors
import com.lastprojects.halo.ui.HaloDimensions
import com.lastprojects.halo.ui.HaloIcons
import com.lastprojects.halo.ui.HaloLayout
import com.lastprojects.halo.ui.HaloRadius
import com.lastprojects.halo.ui.LocalHazeState
import com.lastprojects.halo.ui.glassSource
import com.lastprojects.halo.screens.LocalTitleMenus
import com.lastprojects.halo.screens.TitleMenuOverlays
import com.lastprojects.halo.screens.TitleNavigation
import com.lastprojects.halo.screens.rememberTitleMenuHost
import com.lastprojects.halo.ui.glassSurface
import com.lastprojects.halo.ui.rememberResponsive

/**
 * The signed-in shell: four tabs over one navigation graph, as a frosted bar
 * floating above the content or — on a tablet in landscape — as a rail beside
 * it. Same four tabs, same icons, same accent-marks-selection rule either way.
 *
 * Because the bar floats, screens scroll underneath it and are responsible for
 * ending their own content with [HaloDimensions.TabBarSpace] of bottom padding.
 * A screen that forgets it will hide its last row behind the glass, which is
 * the price of letting poster art bleed through the chrome. The rail does not
 * float — it takes its own column — so beside it that allowance is not merely
 * unnecessary but wrong, which is what [ResponsiveInfo.bottomContentPadding]
 * settles for every screen.
 *
 * The whole graph is registered as the blur source here, so any frosted surface
 * anywhere inside a screen samples that screen's own content.
 */
/** The shared element Home's search button and Search's field are drawn as. */
private const val SearchFieldKey = "search-field"

/** How long a notification's Play waits for the runtime to take in the finished download. */
private const val PlayFromNotificationWaitMs = 5_000L

@OptIn(ExperimentalSharedTransitionApi::class)
@Composable
internal fun HaloShell(
    graph: SessionGraph,
    /** This device's light, dark or system choice; Settings changes it. */
    themeChoice: ThemeChoiceStore,
    /** The app's one playback owner; the player route drives it, nothing else does. */
    playback: PlaybackHost,
    playerSurface: NativePlayerSurface,
    /** See [com.lastprojects.halo.PlatformDependencies.bundledSubtitleFonts]. */
    bundledSubtitleFonts: Set<String>,
    /** The device side of playback: brightness, volume, orientation, sleep. */
    playerSystem: PlayerSystemPort,
    /** Frames behind the player's scrub preview; see [VideoFrameSource]. */
    videoFrames: VideoFrameSource,
    openDownloadsEvents: Flow<Unit>,
    /** Job ids of finished downloads to play, from a notification's Play button. */
    playDownloadEvents: Flow<String>,
    onSignOut: () -> Unit,
    /** Opens the sign-in screen from Halo without an account. */
    onSignIn: () -> Unit,
    modifier: Modifier = Modifier,
    /**
     * Opens the diagnostics harness from Settings. Null in a shipped build,
     * which leaves the row out of the tree entirely rather than rendering a
     * disabled one.
     */
    onOpenDebugGate: (() -> Unit)? = null,
) {
    val navController = rememberNavController()
    val hazeState = rememberHazeState()
    val responsive = rememberResponsive()

    CloseKeyboardOnNavigation(navController)
    LaunchedEffect(navController, openDownloadsEvents) {
        openDownloadsEvents.collect { navController.switchTab(DownloadsRoute) }
    }
    LaunchedEffect(navController, playDownloadEvents) {
        playDownloadEvents.collect { jobId ->
            // A Play tapped on a cold start can come before the runtime has
            // taken in the completion, so wait a little for the entry.
            val entry = withTimeoutOrNull(PlayFromNotificationWaitMs) {
                graph.downloads.entries
                    .map { entries -> entries.firstOrNull { it.jobId == jobId && it.status == DownloadStatus.Done } }
                    .filterNotNull()
                    .first()
            }
            val files = entry?.let(graph.downloads::playbackFiles)
            if (entry == null || files == null) {
                navController.switchTab(DownloadsRoute)
            } else {
                navController.navigate(entry.playerRoute(files))
            }
        }
    }

    val shelves = remember { ShelfSnapshots() }
    // Home's "See all" on Recently watched and My library opens a Library view.
    var libraryView by remember { mutableStateOf<LibraryView?>(null) }

    val titleMenus = rememberTitleMenuHost(
        graph = graph,
        navigation = TitleNavigation(
            openDetail = { navController.openDetail(it) },
            openSources = { navController.navigate(it) },
            playMovie = { meta -> navController.navigate(movieSources(meta)) },
            playDownload = { entry ->
                graph.downloads.playbackFiles(entry)?.let { files -> navController.navigate(entry.playerRoute(files)) }
            },
        ),
    )

    CompositionLocalProvider(LocalHazeState provides hazeState, LocalTitleMenus provides titleMenus.menus) {
        Box(modifier.fillMaxSize().background(HaloColors.Background)) {
            // Home's search button and Search's field are one element: the field
            // glides from where the button was while Search slides in.
            SharedTransitionLayout(Modifier.fillMaxSize()) {
                val sharedScope = this
                NavHost(
                    navController = navController,
                    startDestination = HomeRoute,
                    modifier = Modifier.fillMaxSize().glassSource(hazeState),
                    // Tabs are peers: switching between them is not a journey and gets
                    // no animation, which is also what the platform does with a tab
                    // bar. Only a push onto a covering screen animates, and it animates
                    // in the direction it travels.
                    enterTransition = { if (targetState.destination.isPushed()) pushEnter() else EnterTransition.None },
                    exitTransition = { if (targetState.destination.isPushed()) pushExit() else ExitTransition.None },
                    popEnterTransition = {
                        if (initialState.destination.isPushed()) popEnter() else EnterTransition.None
                    },
                    popExitTransition = {
                        if (initialState.destination.isPushed()) popExit() else ExitTransition.None
                    },
                ) {
                    composable<HomeRoute> {
                        HomeScreen(
                            graph = graph,
                            onOpenSearch = { navController.navigate(SearchRoute) },
                            searchFieldModifier = with(sharedScope) {
                                Modifier.sharedBounds(rememberSharedContentState(SearchFieldKey), animatedVisibilityScope = this@composable)
                            },
                            onOpenDetail = { navController.openDetail(it) },
                            onPlayMovie = { meta -> navController.navigate(movieSources(meta)) },
                            onOpenShelf = { snapshot -> navController.navigate(ShelfRoute(shelves.put(snapshot))) },
                            onOpenHistory = {
                                libraryView = LibraryView.History
                                navController.switchTab(LibraryRoute)
                            },
                            onOpenSettings = { navController.switchTab(SettingsRoute) },
                            onOpenLibrary = {
                                libraryView = LibraryView.Saved
                                navController.switchTab(LibraryRoute)
                            },
                        )
                    }
                    composable<ShelfRoute> { entry ->
                        ShelfScreen(
                            graph = graph,
                            snapshot = shelves[entry.toRoute<ShelfRoute>().key],
                            onBack = { navController.popBackStack() },
                            onOpenDetail = { navController.openDetail(it) },
                        )
                    }
                    composable<SearchRoute> {
                        SearchScreen(
                            graph = graph,
                            fieldModifier = with(sharedScope) {
                                Modifier.sharedBounds(rememberSharedContentState(SearchFieldKey), animatedVisibilityScope = this@composable)
                            },
                            navigation = SearchNavigation(
                                openDetail = { navController.openDetail(it) },
                                openPerson = { navController.navigate(it) },
                                play = { navController.navigate(it) },
                                openSettings = { navController.switchTab(SettingsRoute) },
                                close = { navController.popBackStack() },
                            ),
                        )
                    }
                    composable<PersonRoute> { entry ->
                        val route = entry.toRoute<PersonRoute>()
                        PersonScreen(
                            graph = graph,
                            tmdbId = route.tmdbId,
                            name = route.name,
                            photo = route.photo,
                            onBack = { navController.popBackStack() },
                            onOpenDetail = { navController.openDetail(it) },
                        )
                    }
                    composable<LibraryRoute> {
                        LibraryScreen(
                            graph = graph,
                            onOpenDetail = { navController.openDetail(it) },
                            onOpenSources = { navController.navigate(it) },
                            requestedView = libraryView,
                            onViewRequestTaken = { libraryView = null },
                        )
                    }
                    composable<DetailRoute> { entry ->
                        val route = entry.toRoute<DetailRoute>()
                        DetailScreen(
                            graph = graph,
                            type = route.type,
                            metaId = route.metaId,
                            onBack = { navController.popBackStack() },
                            onPlayMovie = { meta -> navController.navigate(movieSources(meta)) },
                            onPlayEpisode = { meta, video -> navController.navigate(episodeSources(meta, video)) },
                            onOpenDetail = { navController.openDetail(it) },
                            onOpenShelf = { snapshot -> navController.navigate(ShelfRoute(shelves.put(snapshot))) },
                            onOpenPerson = { navController.navigate(it) },
                            // Where there is room beside the title, the picker
                            // arrives as a rail over it instead of as a screen that
                            // replaces it. The routes it builds are the same ones
                            // the pushed picker is given.
                            sourcesRequest = { meta, video ->
                                navController.sourcesRequest(
                                    if (video == null) movieSources(meta) else episodeSources(meta, video),
                                )
                            },
                        )
                    }
                    composable<StreamsRoute> { entry ->
                        val route = entry.toRoute<StreamsRoute>()
                        StreamsScreen(
                            graph = graph,
                            type = route.type,
                            metaId = route.metaId,
                            videoId = route.videoId,
                            kicker = route.sourcesKicker,
                            title = route.sourcesTitle,
                            onBack = { navController.popBackStack() },
                            onOpenPlayback = { navController.switchTab(SettingsRoute) },
                            downloadMedia = { addon, stream, url -> route.downloadMedia(addon, stream, url) },
                            onPlay = { addon, stream ->
                                val url = stream.url ?: return@StreamsScreen
                                // The picker is replaced rather than stacked, so
                                // leaving the player returns to the title. Being
                                // handed the source list again after choosing from
                                // it reads as the choice not having taken.
                                navController.navigate(route.playerRoute(addon, stream, url)) {
                                    popUpTo<StreamsRoute> { inclusive = true }
                                }
                            },
                        )
                    }
                    composable<PlayerRoute> { entry ->
                        val route = entry.toRoute<PlayerRoute>()
                        AlwaysDark {
                            PlayerScreen(
                                graph = graph,
                                playback = playback,
                                surface = playerSurface,
                                bundledSubtitleFonts = bundledSubtitleFonts,
                                system = playerSystem,
                                videoFrames = videoFrames,
                                context = route.playbackContext(),
                                // Both outcomes replace the player rather than stacking
                                // on it, so back still returns to the title rather than
                                // walking every episode watched in this sitting.
                                onSelectEpisode = { choice ->
                                    when (choice) {
                                        is EpisodeChoice.Resolved ->
                                            navController.navigate(route.withContext(choice.context)) {
                                                popUpTo<PlayerRoute> { inclusive = true }
                                            }
                                        is EpisodeChoice.NeedsSource ->
                                            navController.navigate(route.episodeSources(choice)) {
                                                popUpTo<PlayerRoute> { inclusive = true }
                                            }
                                    }
                                },
                                onPickAnotherSource = if (route.recordsHistory) {
                                    {
                                        navController.navigate(route.sourcesRoute()) {
                                            popUpTo<PlayerRoute> { inclusive = true }
                                        }
                                    }
                                } else {
                                    null
                                },
                                onBack = { navController.popBackStack() },
                            )
                        }
                    }
                    composable<DownloadsRoute> {
                        DownloadsScreen(
                            graph = graph,
                            onPlay = { entry ->
                                // Stacked rather than replacing: leaving playback
                                // returns to the list it was started from, which is
                                // the tab the viewer is standing in.
                                graph.downloads.playbackFiles(entry)?.let { files ->
                                    navController.navigate(entry.playerRoute(files))
                                }
                            },
                        )
                    }
                    composable<SettingsRoute> {
                        SettingsScreen(
                            graph = graph,
                            themeChoice = themeChoice,
                            onSignOut = onSignOut,
                            onSignIn = onSignIn,
                            onOpenDebugGate = onOpenDebugGate,
                            onOpenAddons = { navController.navigate(AddonsRoute) },
                        )
                    }
                    composable<AddonsRoute> {
                        AddonsScreen(
                            graph = graph,
                            // The rail opens it as a destination of its own; only
                            // the tab bar's layout reaches it from Settings.
                            onBack = if (responsive.usesNavigationRail) null else { { navController.popBackStack() } },
                            onOpenAddon = { id, global -> navController.navigate(AddonRoute(id, global)) },
                        )
                    }
                    composable<AddonRoute> { entry ->
                        val route = entry.toRoute<AddonRoute>()
                        AddonPage(
                            graph = graph,
                            id = route.id,
                            global = route.global,
                            onBack = { navController.popBackStack() },
                        )
                    }
                }
            }
            // Both are chrome over the same graph, and exactly one of them is
            // ever in use: the rail replaces the bar in landscape rather than
            // joining it.
            // Kept here, not in the bar or rail: turning a tablet swaps one for
            // the other, and the tab a title page was opened from stays lit.
            val currentTab = rememberCurrentTab(navController)
            if (responsive.usesNavigationRail) {
                HaloNavRail(
                    navController = navController,
                    current = currentTab,
                    modifier = Modifier.align(Alignment.CenterStart),
                    // The account at the rail's foot, as on the desktop; it
                    // opens Settings, where the account is managed.
                    account = { AccountAvatar(graph, onClick = { navController.switchTab(SettingsRoute) }) },
                )
            } else {
                HaloTabBar(navController, currentTab, Modifier.align(Alignment.BottomCenter))
            }
            TitleMenuOverlays(titleMenus, Modifier.align(Alignment.BottomCenter))
        }
    }
}

/**
 * Puts the keyboard away as soon as another screen opens. The screen being left
 * keeps its field focused until the slide ends, and an open keyboard takes the
 * next Back for itself.
 */
@Composable
private fun CloseKeyboardOnNavigation(navController: NavHostController) {
    val focusManager = LocalFocusManager.current

    DisposableEffect(navController, focusManager) {
        val listener = NavController.OnDestinationChangedListener { _, _, _ -> focusManager.clearFocus() }
        navController.addOnDestinationChangedListener(listener)

        onDispose { navController.removeOnDestinationChangedListener(listener) }
    }
}

/**
 * How long a push takes. Short enough to feel like a response to the tap rather
 * than a scene change, and the same in both directions so back never feels like
 * a different gesture from forward.
 */
private val PushSpec = tween<IntOffset>(durationMillis = 300, easing = FastOutSlowInEasing)

/**
 * How far the screen being left behind travels: a fraction of the way, not off
 * the edge. The two screens moving at different speeds is what reads as one
 * sliding *over* the other rather than the pair sliding sideways together.
 */
private const val ParallaxFraction = 3

/** The pushed screen arrives from the trailing edge. */
private fun AnimatedContentTransitionScope<NavBackStackEntry>.pushEnter(): EnterTransition =
    slideIntoContainer(AnimatedContentTransitionScope.SlideDirection.Start, PushSpec)

/** The screen underneath drifts a third of the way out, and waits there. */
private fun AnimatedContentTransitionScope<NavBackStackEntry>.pushExit(): ExitTransition =
    slideOutOfContainer(AnimatedContentTransitionScope.SlideDirection.Start, PushSpec) { full ->
        full / ParallaxFraction
    }

/** Popping is the exact mirror: what drifted out drifts back in from where it went. */
private fun AnimatedContentTransitionScope<NavBackStackEntry>.popEnter(): EnterTransition =
    slideIntoContainer(AnimatedContentTransitionScope.SlideDirection.End, PushSpec) { full ->
        full / ParallaxFraction
    }

/** And the pushed screen leaves the way it came, out through the trailing edge. */
private fun AnimatedContentTransitionScope<NavBackStackEntry>.popExit(): ExitTransition =
    slideOutOfContainer(AnimatedContentTransitionScope.SlideDirection.End, PushSpec)

/** True for destinations pushed over a tab. See [PushedRoutes]. */
private fun NavDestination?.isPushed(): Boolean =
    this != null && PushedRoutes.any { route -> hierarchy.any { it.hasRoute(route) } }

/**
 * The tab the current screen belongs to: the destination itself when it is a
 * tab, else the last tab shown, which a title page or a "See all" grid was
 * pushed over and keeps lit underneath it.
 */
@Composable
private fun rememberCurrentTab(navController: NavHostController): Tab? {
    val entry by navController.currentBackStackEntryAsState()
    val destination = entry?.destination
    // Saved by position, so it also outlasts the activity being recreated.
    var lastTab by rememberSaveable { mutableStateOf<Int?>(null) }
    val own = tabs.indexOfFirst { tab -> destination?.hierarchy?.any { it.hasRoute(tab.route::class) } == true }
    LaunchedEffect(own) { if (own >= 0) lastTab = own }
    return tabs.getOrNull(if (own >= 0) own else lastTab ?: -1)
}

/**
 * A tab press always ends on that tab's own screen: another tab opens at its
 * main screen (see [switchTab]); the lit tab, pressed from a screen pushed over
 * it, goes back to it. Pressed on its own screen it does nothing.
 */
private fun NavHostController.pressTab(tab: Tab, current: Tab?, onTabItself: Boolean) {
    when {
        tab != current -> switchTab(tab.route)
        !onTabItself -> popBackStack(tab.route, inclusive = false)
    }
}

/** True for destinations that replace the shell chrome. See [ChromeCoveringRoutes]. */
private fun NavDestination?.coversChrome(): Boolean =
    this != null && ChromeCoveringRoutes.any { route -> hierarchy.any { it.hasRoute(route) } }

/**
 * True for destinations that take the navigation rail down as well.
 *
 * A shorter list than [ChromeCoveringRoutes] on purpose: those screens cover the
 * bar because a phone has no room to keep it, and a tablet in landscape does.
 * Only the player, which owns the whole window, takes the rail with it.
 */
private fun NavDestination?.coversRail(): Boolean =
    this != null && hierarchy.any { it.hasRoute(PlayerRoute::class) }

private class Tab(
    val route: Any,
    val label: String,
    val icon: ImageVector,
    val activeIcon: ImageVector,
)

/** The rail's Search entry; the tab bar has none, as Home's search box sits right above it. */
private val RailSearch = Tab(SearchRoute, "Search", HaloIcons.NavSearch, HaloIcons.NavSearch)

/**
 * The rail's Add-ons entry, as on the desktop's rail. The phone's bar has no
 * room for it; there Add-ons opens from Settings.
 */
private val RailAddons = Tab(AddonsRoute, "Add-ons", HaloIcons.Addons, HaloIcons.Addons)

private val tabs = listOf(
    Tab(HomeRoute, "Home", HaloIcons.NavHome, HaloIcons.NavHome),
    Tab(LibraryRoute, "Library", HaloIcons.NavLibrary, HaloIcons.NavLibrary),
    Tab(DownloadsRoute, "Downloads", HaloIcons.NavDownloads, HaloIcons.NavDownloads),
    Tab(SettingsRoute, "Settings", HaloIcons.NavSettings, HaloIcons.NavSettings),
)

/**
 * Tall enough for the icon, the gap, and a full label line plus padding. The
 * row clips rather than growing, so anything short here silently beheads every
 * label instead of pushing the bar taller.
 */
private val TabBarHeight = 56.dp
private val TabIconSize = 24.dp

@Composable
private fun HaloTabBar(navController: NavHostController, current: Tab?, modifier: Modifier = Modifier) {
    val entry by navController.currentBackStackEntryAsState()
    val destination = entry?.destination
    val onTabItself = current != null && destination?.hierarchy?.any { it.hasRoute(current.route::class) } == true

    // Screens that own the whole viewport hide the bar rather than having it
    // float over their controls. It leaves downwards, with the push, instead
    // of blinking out of existence while the screen it belongs to is still on
    // screen. Returning slides it back up under the returning screen.
    AnimatedVisibility(
        visible = !destination.coversChrome(),
        modifier = modifier,
        enter = slideInVertically(PushSpec) { height -> height },
        exit = slideOutVertically(PushSpec) { height -> height },
    ) {
        Column(Modifier.fillMaxWidth().glassSurface(HaloColors.TabBarTint)) {
            Box(Modifier.fillMaxWidth().height(1.dp).background(HaloColors.GlassBorder))
            Row(
                // The inset padding sits inside the glass so the frosted fill runs
                // to the bottom of the screen, under the home indicator, instead of
                // stopping short and leaving an opaque strip beneath it.
                Modifier
                    .fillMaxWidth()
                    .windowInsetsPadding(WindowInsets.navigationBars)
                    .height(TabBarHeight),
            ) {
                tabs.forEach { tab ->
                    TabButton(
                        tab = tab,
                        selected = tab == current,
                        modifier = Modifier.weight(1f),
                        onClick = { navController.pressTab(tab, current, onTabItself) },
                    )
                }
            }
        }
    }
}

@Composable
private fun TabButton(tab: Tab, selected: Boolean, onClick: () -> Unit, modifier: Modifier = Modifier) {
    // Unselected tabs stay bright rather than dimmed: the bar is translucent, so
    // a low-contrast label competes with whatever poster art is scrolling behind
    // it. The accent marks the selection instead.
    val tint = if (selected) HaloColors.Accent else HaloColors.Text
    Column(
        modifier = modifier
            .selectable(selected = selected, role = Role.Tab, onClick = onClick)
            .padding(vertical = 6.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Icon(
            imageVector = if (selected) tab.activeIcon else tab.icon,
            // The label below already names this tab; describing the icon too
            // would make every tab announce itself twice.
            contentDescription = null,
            tint = tint,
            modifier = Modifier.size(TabIconSize),
        )
        Text(
            text = tab.label,
            color = tint,
            fontSize = 10.sp,
            fontWeight = FontWeight.SemiBold,
            modifier = Modifier.padding(top = 2.dp),
        )
    }
}

/**
 * The tab bar turned on its side, for a landscape tablet.
 *
 * It floats over the content exactly as the bar does — screens inset their own
 * leading edge by [HaloLayout.NavRailWidth], the way they allow for
 * [HaloDimensions.TabBarSpace] at the bottom — so the glass has something to
 * frost. A rail with the content stopping at its edge would have nothing behind
 * it to blur, and the tint alone does not read as glass.
 *
 * Only the player takes the rail down: it owns the whole window, and every other
 * screen keeps it, because losing it for a title would make going back to
 * Library a two-step trip on a device with room for both.
 */
@Composable
private fun HaloNavRail(
    navController: NavHostController,
    current: Tab?,
    modifier: Modifier = Modifier,
    account: @Composable () -> Unit,
) {
    val entry by navController.currentBackStackEntryAsState()
    val destination = entry?.destination
    val onTabItself = current != null && destination?.hierarchy?.any { it.hasRoute(current.route::class) } == true
    val onSearch = destination?.hierarchy?.any { it.hasRoute(SearchRoute::class) } == true
    // An add-on's own page belongs to Add-ons too.
    val onAddons = destination?.hierarchy?.any { it.hasRoute(AddonsRoute::class) || it.hasRoute(AddonRoute::class) } == true

    AnimatedVisibility(
        visible = !destination.coversRail(),
        modifier = modifier,
        // Leaves towards the leading edge, with the push that took it down,
        // rather than blinking out while the screen it belongs to is still up.
        enter = slideInHorizontally(PushSpec) { width -> -width },
        exit = slideOutHorizontally(PushSpec) { width -> -width },
    ) {
        Box(Modifier.fillMaxHeight().width(HaloLayout.NavRailWidth)) {
            Column(
                modifier = Modifier
                    .fillMaxSize()
                    .glassSurface(HaloColors.TabBarTint)
                    // Inside the glass, so the frosted fill runs into the
                    // cutout and under the home indicator instead of stopping
                    // short of them. Only the sides this rail can actually
                    // touch: it is pinned to the leading edge at a fixed width.
                    .windowInsetsPadding(
                        WindowInsets.safeDrawing.only(WindowInsetsSides.Start + WindowInsetsSides.Vertical),
                    )
                    .padding(top = RailTopPadding, bottom = RailBottomPadding),
                horizontalAlignment = Alignment.CenterHorizontally,
            ) {
                AppMark()
                // The tabs are their own group so the gap under the mark is the
                // one stated here, rather than that gap plus a tab's spacing.
                Column(
                    modifier = Modifier.padding(top = RailMarkGap),
                    horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.spacedBy(RailTabGap),
                ) {
                    tabs.forEachIndexed { index, tab ->
                        RailTabButton(
                            tab = tab,
                            // Search or Add-ons, while open, is the one lit:
                            // the tab it was opened over stays underneath, unlit.
                            selected = tab == current && !onSearch && !onAddons,
                            onClick = { navController.pressTab(tab, current, onTabItself) },
                        )
                        // Second, as on the desktop's rail. Search is not a tab
                        // but a screen opened over one; this opens it, and the
                        // tabs close it again as they close any pushed screen.
                        if (index == 0) {
                            RailTabButton(
                                tab = RailSearch,
                                selected = onSearch,
                                onClick = {
                                    if (!onSearch) navController.navigate(SearchRoute) { launchSingleTop = true }
                                },
                            )
                        }
                        // After Downloads, as on the desktop's rail. Opened over
                        // the current tab like Search; pressed on an add-on's
                        // own page, it goes back to the list.
                        if (tab.route == DownloadsRoute) {
                            RailTabButton(
                                tab = RailAddons,
                                selected = onAddons,
                                onClick = {
                                    if (!navController.popBackStack(AddonsRoute, inclusive = false)) {
                                        navController.navigate(AddonsRoute) { launchSingleTop = true }
                                    }
                                },
                            )
                        }
                    }
                }
                Spacer(Modifier.weight(1f))
                account()
            }
            // The trailing edge, drawn over the fill rather than as padding
            // inside it, so the rail stays exactly its stated width.
            Box(
                Modifier
                    .align(Alignment.CenterEnd)
                    .fillMaxHeight()
                    .width(1.dp)
                    .background(HaloColors.GlassBorder),
            )
        }
    }
}

private val RailTopPadding = 18.dp
private val RailBottomPadding = 14.dp
private val RailTabGap = 2.dp
private val RailMarkGap = 24.dp
private val RailMarkSize = 34.dp
private val RailTabShape = RoundedCornerShape(14.dp)

/** The canonical Halo mark used by the main app. */
@Composable
private fun AppMark() {
    HaloMark(Modifier.size(RailMarkSize))
}

/** Selected tabs are tinted rather than filled: the rail is translucent too. */
private val RailSelectedFill: Color @Composable @ReadOnlyComposable get() = HaloColors.Accent.copy(alpha = 0.14f)

@Composable
private fun RailTabButton(tab: Tab, selected: Boolean, onClick: () -> Unit) {
    val tint = if (selected) HaloColors.Accent else HaloColors.Text
    Column(
        modifier = Modifier
            .width(HaloLayout.NavRailTabWidth)
            .clip(RailTabShape)
            .background(if (selected) RailSelectedFill else Color.Transparent)
            .selectable(selected = selected, role = Role.Tab, onClick = onClick)
            .padding(vertical = 10.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        Icon(
            imageVector = if (selected) tab.activeIcon else tab.icon,
            // The label below already names this tab.
            contentDescription = null,
            tint = tint,
            modifier = Modifier.size(TabIconSize),
        )
        Text(
            text = tab.label,
            color = tint,
            fontSize = 10.5.sp,
            fontWeight = FontWeight.SemiBold,
        )
    }
}

/**
 * What the sources rail needs to show and act on one video's sources.
 *
 * Built from the same [StreamsRoute] the pushed picker would have been given, so
 * the rail and the screen cannot disagree about what is being played, what it is
 * called, or what a download of it would be.
 */
private fun NavHostController.sourcesRequest(route: StreamsRoute) = SourcesRequest(
    type = route.type,
    metaId = route.metaId,
    videoId = route.videoId,
    title = route.displayTitle,
    onPlay = { addon, stream ->
        val url = stream.url
        if (url != null) {
            // Stacked on the title rather than replacing it: the rail never
            // took the title's place, so there is nothing for leaving playback
            // to fall back to but the title itself.
            navigate(route.playerRoute(addon, stream, url))
        }
    },
    downloadMedia = { addon, stream, url -> route.downloadMedia(addon, stream, url) },
    onOpenPlayback = { switchTab(SettingsRoute) },
)

/**
 * Opens a title from any browse surface.
 *
 * Every one of them hands over the same [MetaRef], so the three entry points into
 * detail cannot disagree about how a title is addressed.
 */
private fun NavHostController.openDetail(ref: MetaRef) =
    navigate(DetailRoute(type = ref.type, metaId = ref.metaId))

/**
 * Opens a tab at its own screen, whatever was open before.
 *
 * Popping back to the graph's start destination keeps back from walking the
 * history of visited tabs, and drops any title page or "See all" grid pushed
 * over the tab being left. Nothing is saved or restored: a tab press always
 * lands on that tab's main screen, never on a page opened inside it earlier,
 * so the bar is a dependable way home from anywhere.
 */
private fun NavHostController.switchTab(route: Any) {
    navigate(route) {
        popUpTo(graph.findStartDestination().id)
        launchSingleTop = true
    }
}
