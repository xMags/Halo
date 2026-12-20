package com.lastprojects.halo.tv

import androidx.activity.compose.BackHandler
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.foundation.background
import androidx.compose.foundation.focusGroup
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusDirection
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.navigation.NavDestination
import androidx.navigation.NavDestination.Companion.hasRoute
import androidx.navigation.NavDestination.Companion.hierarchy
import androidx.navigation.NavGraph.Companion.findStartDestination
import androidx.navigation.NavHostController
import androidx.navigation.compose.currentBackStackEntryAsState
import kotlin.reflect.KClass
import kotlinx.coroutines.delay
import com.lastprojects.halo.SessionGraph
import com.lastprojects.halo.shell.AddonsRoute
import com.lastprojects.halo.shell.DetailRoute
import com.lastprojects.halo.shell.HomeRoute
import com.lastprojects.halo.shell.LibraryRoute
import com.lastprojects.halo.shell.PersonRoute
import com.lastprojects.halo.shell.PlayerRoute
import com.lastprojects.halo.shell.SearchRoute
import com.lastprojects.halo.shell.SettingsRoute
import com.lastprojects.halo.shell.ShelfRoute
import com.lastprojects.halo.shell.StreamsRoute
import com.lastprojects.halo.tv.kit.LocalTvFocusTracker
import com.lastprojects.halo.tv.kit.TvConfirmDialog
import com.lastprojects.halo.ui.HaloColors
import com.lastprojects.halo.ui.HaloIcons

/** A rail entry: a top-level destination. */
internal class TvRailItem(val route: Any, val label: String, val icon: ImageVector, val motion: TvRailMotion?)

internal val TvRailItems = listOf(
    TvRailItem(HomeRoute, "Home", HaloIcons.NavHome, TvRailMotion.Home),
    TvRailItem(SearchRoute, "Search", HaloIcons.NavSearch, TvRailMotion.Search),
    TvRailItem(LibraryRoute, "Library", HaloIcons.NavLibrary, TvRailMotion.Library),
    TvRailItem(AddonsRoute, "Add-ons", HaloIcons.Addons, TvRailMotion.Addons),
    TvRailItem(SettingsRoute, "Settings", HaloIcons.NavSettings, TvRailMotion.Settings),
)

/** Destinations the rail stands beside; every other one covers the screen. */
private val RailRoutes: List<KClass<*>> = listOf(SearchRoute::class, HomeRoute::class, LibraryRoute::class, AddonsRoute::class, SettingsRoute::class)

/**
 * Full-screen destinations, opened from a screen and left with Back: a title
 * page, its sources, the player, a "See all" grid and a person page.
 */
private val CoveringRoutes: List<KClass<*>> =
    listOf(DetailRoute::class, StreamsRoute::class, PlayerRoute::class, ShelfRoute::class, PersonRoute::class)

internal fun NavDestination?.isRoute(route: KClass<*>): Boolean =
    this != null && hierarchy.any { it.hasRoute(route) }

/**
 * Opens a top-level destination at its own screen. Popping to the start keeps
 * Back from walking every destination visited.
 */
internal fun NavHostController.switchTo(route: Any) {
    navigate(route) {
        popUpTo(graph.findStartDestination().id)
        launchSingleTop = true
    }
}

/**
 * The TV shell's frame: the rail on the left, [content] (the navigation host)
 * filling the screen behind it, and the Back rules for top-level screens: Back
 * from Search, Library, Add-ons or Settings goes Home, and Back on Home asks to exit.
 */
@Composable
internal fun TvShellFrame(
    graph: SessionGraph,
    navController: NavHostController,
    onExitApp: () -> Unit,
    content: @Composable () -> Unit,
) {
    val entry by navController.currentBackStackEntryAsState()
    val destination = entry?.destination
    val onHome = destination.isRoute(HomeRoute::class)
    val onOtherTopLevel = RailRoutes.any { destination.isRoute(it) } && !onHome
    val railVisible = destination != null && CoveringRoutes.none { destination.isRoute(it) }
    var askExit by remember { mutableStateOf(false) }
    val contentFocus = remember { FocusRequester() }
    val tracker = LocalTvFocusTracker.current
    // The screen control that had focus when Left took it into the rail.
    var returnTo by remember { mutableStateOf<FocusRequester?>(null) }
    val focusContent: () -> Unit = {
        val back = returnTo
        val restored = back != null && runCatching { back.requestFocus(FocusDirection.Enter) }.getOrDefault(false)
        if (!restored) runCatching { contentFocus.requestFocus(FocusDirection.Enter) }
    }
    var railFocused by remember { mutableStateOf(false) }
    // True while the rail has focus because Left put it there.
    var railChosen by remember { mutableStateOf(false) }
    // Focus can land in the rail without the viewer asking: a screen change
    // where the old screen's focused control went away mid-change and the
    // window took focus back, or a control that disappeared (a Try again
    // button once its retry worked). Once things have settled, the screen
    // gets it, tried again for a while: a screen still loading has nothing to
    // focus.
    LaunchedEffect(entry?.id, railFocused) {
        // Cleared here rather than as focus moves: entering with Left is
        // redirected to the current destination, and the rail can report a
        // moment without focus on the way, which must not forget the Left.
        if (!railFocused) {
            railChosen = false
            tracker.inRailByChoice = false
            return@LaunchedEffect
        }
        if (railChosen) return@LaunchedEffect
        delay(SettleMs)
        repeat(SettleTries) {
            if (!railFocused || railChosen) return@LaunchedEffect
            returnTo = null
            focusContent()
            delay(SettleRetryMs)
        }
    }

    // The viewer is done with the rail: the next screen may take focus.
    fun leaveRailForScreen() {
        railChosen = false
        tracker.inRailByChoice = false
    }

    BackHandler(enabled = onOtherTopLevel) { navController.switchTo(HomeRoute) }
    BackHandler(enabled = onHome && !askExit) { askExit = true }

    Box(Modifier.fillMaxSize().background(HaloColors.Background)) {
        // One group, so the rail can hand focus to the screen. Not a focus
        // restorer: during a screen change the old screen is still drawn,
        // and restoring into it would lose focus once it is gone.
        Box(Modifier.fillMaxSize().focusRequester(contentFocus).focusGroup()) {
            content()
        }
        AnimatedVisibility(visible = railVisible, enter = fadeIn(), exit = fadeOut()) {
            TvRail(
                graph = graph,
                isCurrent = { item -> destination.isRoute(item.route::class) },
                onSelect = { item ->
                    if (!destination.isRoute(item.route::class)) {
                        // Choosing a destination hands focus to it.
                        leaveRailForScreen()
                        navController.switchTo(item.route)
                    }
                },
                onAccount = {
                    leaveRailForScreen()
                    navController.switchTo(SettingsRoute)
                },
                onEnterFromScreen = {
                    returnTo = tracker.last
                    railChosen = true
                    tracker.inRailByChoice = true
                },
                onLeave = focusContent,
                onFocusChange = { focused -> railFocused = focused },
            )
        }
        if (askExit) {
            TvConfirmDialog(
                title = "Exit Halo?",
                message = null,
                confirmLabel = "Exit",
                cancelLabel = "Stay",
                // Back twice must not quit by accident.
                cancelFirst = true,
                onConfirm = {
                    askExit = false
                    onExitApp()
                },
                onDismiss = { askExit = false },
            )
        }
    }
}

/** Longer than a screen change's cross-fade. */
private const val SettleMs = 400L

/** Retries every [SettleRetryMs] for up to about five seconds. */
private const val SettleTries = 40
private const val SettleRetryMs = 120L
