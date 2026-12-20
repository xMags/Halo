package com.lastprojects.halo.tv

import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.navigation.compose.NavHost
import androidx.navigation.compose.composable
import androidx.navigation.compose.rememberNavController
import androidx.navigation.toRoute
import com.lastprojects.halo.NativePlayerSurface
import com.lastprojects.halo.PlaybackHost
import com.lastprojects.halo.SessionGraph
import com.lastprojects.halo.browse.VideoDecoderSupport
import com.lastprojects.halo.player.PlayerSystemPort
import com.lastprojects.halo.screens.player.EpisodeChoice
import com.lastprojects.halo.shell.episodeSources
import com.lastprojects.halo.shell.playbackContext
import com.lastprojects.halo.shell.sourcesRoute
import com.lastprojects.halo.shell.withContext
import com.lastprojects.halo.tv.player.TvAudioOutput
import com.lastprojects.halo.tv.player.TvDisplayModeHold
import com.lastprojects.halo.tv.player.TvDolbyVisionSources
import com.lastprojects.halo.tv.player.TvPlaybackEngines
import com.lastprojects.halo.tv.settings.TvAddonsScreen
import com.lastprojects.halo.tv.settings.TvSettingsScreen
import com.lastprojects.halo.tv.player.TvPlaybackPreferences
import com.lastprojects.halo.tv.player.TvPlayerScreen
import com.lastprojects.halo.tv.player.TvSourceFallback
import com.lastprojects.halo.tv.player.tvVideoDecoders
import com.lastprojects.halo.screens.ShelfSnapshots
import com.lastprojects.halo.screens.TitleNavigation
import com.lastprojects.halo.screens.rememberTitleMenuHost
import com.lastprojects.halo.shell.AddonsRoute
import com.lastprojects.halo.shell.DetailRoute
import com.lastprojects.halo.shell.HomeRoute
import com.lastprojects.halo.shell.LibraryRoute
import com.lastprojects.halo.shell.SearchRoute
import com.lastprojects.halo.shell.SettingsRoute
import com.lastprojects.halo.shell.PersonRoute
import com.lastprojects.halo.shell.PlayerRoute
import com.lastprojects.halo.shell.ShelfRoute
import com.lastprojects.halo.shell.StreamsRoute
import com.lastprojects.halo.shell.playerRoute
import com.lastprojects.halo.shell.movieSources
import com.lastprojects.halo.tv.browse.TvBrowseNavigation
import com.lastprojects.halo.tv.browse.TvDetailScreen
import com.lastprojects.halo.tv.browse.TvHomeScreen
import com.lastprojects.halo.tv.browse.TvLibraryScreen
import com.lastprojects.halo.tv.browse.TvPersonScreen
import com.lastprojects.halo.tv.browse.TvSearchScreen
import com.lastprojects.halo.tv.browse.TvShelfScreen
import com.lastprojects.halo.tv.browse.TvSourcesScreen

/**
 * The signed-in TV app: the shell frame around one navigation graph over the
 * same routes the phone uses. There is no Downloads destination on TV, and
 * the title menus leave download actions out.
 */
@Composable
internal fun TvShell(
    graph: SessionGraph,
    /** The app's one playback owner; the player route drives it. */
    playback: PlaybackHost,
    playerSurface: NativePlayerSurface,
    playerSystem: PlayerSystemPort,
    /** This TV's own playback settings (frame rate, surround). */
    playbackPreferences: TvPlaybackPreferences,
    audioOutput: TvAudioOutput,
    /** Dolby Vision sources this TV shows wrongly, for the sources page, the fallback and the player. */
    dolbyVision: TvDolbyVisionSources,
    /** The TV's player: which engine plays, and the hand-over between them. */
    engines: TvPlaybackEngines,
    onSignOut: () -> Unit,
    /** Halo without an account: back to the sign-in screen. */
    onSignIn: () -> Unit,
    onExitApp: () -> Unit,
) {
    val navController = rememberNavController()
    val shelves = remember { ShelfSnapshots() }
    // Home's "See all" on Recently watched opens Library on its History view.
    var libraryHistory by remember { mutableStateOf(false) }
    // What this TV's decoders play, read once off the main thread; the
    // sources page waits on it, and the player's fallback reads the same cache.
    val decoders by produceState<VideoDecoderSupport?>(null, playbackPreferences) {
        value = tvVideoDecoders(playbackPreferences.hardwareDecodingAtStart)
    }
    // The film's display mode, held while one player follows another.
    val displayMode = remember { TvDisplayModeHold() }
    val sourceFallback = remember(graph, playbackPreferences, dolbyVision) {
        TvSourceFallback(graph, playbackPreferences.hardwareDecodingAtStart, dolbyVision = dolbyVision)
    }

    val titleMenus = rememberTitleMenuHost(
        graph = graph,
        navigation = TitleNavigation(
            openDetail = { navController.navigate(DetailRoute(it.type, it.metaId)) },
            openSources = { navController.navigate(it) },
            playMovie = { navController.navigate(movieSources(it)) },
            // A TV keeps no downloads, so nothing offers to play one.
            playDownload = {},
        ),
        offersDownloads = false,
    )
    val navigation = remember(navController) {
        TvBrowseNavigation(
            openDetail = { navController.navigate(DetailRoute(it.type, it.metaId)) },
            openSources = { navController.navigate(it) },
            playMovie = { navController.navigate(movieSources(it)) },
            openShelf = { navController.navigate(ShelfRoute(shelves.put(it))) },
            openPerson = { navController.navigate(it) },
            play = { navController.navigate(it) },
            openLibrary = { history ->
                libraryHistory = history
                navController.switchTo(LibraryRoute)
            },
            openAddons = { navController.switchTo(AddonsRoute) },
            back = { navController.popBackStack() },
        )
    }

    TvShellFrame(graph = graph, navController = navController, onExitApp = onExitApp) {
        Box(Modifier.fillMaxSize()) {
            NavHost(
                navController = navController,
                startDestination = HomeRoute,
                // A short cross-fade: sliding screens read poorly from across a room.
                enterTransition = { fadeIn(tween(FadeMs)) },
                exitTransition = { fadeOut(tween(FadeMs)) },
                popEnterTransition = { fadeIn(tween(FadeMs)) },
                popExitTransition = { fadeOut(tween(FadeMs)) },
            ) {
                composable<HomeRoute> { TvHomeScreen(graph, navigation, titleMenus.menus) }
                composable<SearchRoute> { TvSearchScreen(graph, navigation, titleMenus.menus) }
                composable<LibraryRoute> {
                    TvLibraryScreen(
                        graph = graph,
                        navigation = navigation,
                        menus = titleMenus.menus,
                        openHistory = libraryHistory,
                        onHistoryTaken = { libraryHistory = false },
                    )
                }
                composable<AddonsRoute> { TvAddonsScreen(graph) }
                composable<SettingsRoute> {
                    TvSettingsScreen(graph = graph, preferences = playbackPreferences, onSignOut = onSignOut, onSignIn = onSignIn)
                }
                composable<DetailRoute> { entry ->
                    val route = entry.toRoute<DetailRoute>()
                    TvDetailScreen(graph, route.type, route.metaId, navigation, titleMenus.menus)
                }
                composable<ShelfRoute> { entry ->
                    TvShelfScreen(graph, shelves[entry.toRoute<ShelfRoute>().key], navigation, titleMenus.menus)
                }
                composable<PersonRoute> { entry ->
                    val route = entry.toRoute<PersonRoute>()
                    TvPersonScreen(graph, route.tmdbId, route.name, route.photo, navigation, titleMenus.menus)
                }
                composable<StreamsRoute> { entry ->
                    val route = entry.toRoute<StreamsRoute>()
                    TvSourcesScreen(graph, route, decoders, dolbyVision) { addon, stream ->
                        val url = stream.url ?: return@TvSourcesScreen
                        // The viewer's own choice starts a new run of automatic switches.
                        sourceFallback.reset()
                        // The picker is replaced rather than stacked, so
                        // leaving the player returns to the title.
                        navController.navigate(route.playerRoute(addon, stream, url)) {
                            popUpTo<StreamsRoute> { inclusive = true }
                        }
                    }
                }
                composable<PlayerRoute> { entry ->
                    val route = entry.toRoute<PlayerRoute>()
                    TvPlayerScreen(
                        graph = graph,
                        playback = playback,
                        surface = playerSurface,
                        system = playerSystem,
                        preferences = playbackPreferences,
                        audioOutput = audioOutput,
                        dolbyVision = dolbyVision,
                        engines = engines,
                        displayMode = displayMode,
                        context = route.playbackContext(),
                        // Both replace the player rather than stacking on it, so
                        // Back still returns to the title.
                        onSelectEpisode = { choice ->
                            when (choice) {
                                is EpisodeChoice.Resolved -> {
                                    // Another player follows: the film's display mode stays for it.
                                    displayMode.expectNext()
                                    navController.navigate(route.withContext(choice.context)) {
                                        popUpTo<PlayerRoute> { inclusive = true }
                                    }
                                }
                                is EpisodeChoice.NeedsSource -> navController.navigate(route.episodeSources(choice)) {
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
                        sourceFallback = if (route.recordsHistory) sourceFallback else null,
                        onPlaySource = { addon, stream ->
                            val url = stream.url
                            if (url != null) {
                                // Another player follows: the film's display mode stays for it.
                                displayMode.expectNext()
                                navController.navigate(route.sourcesRoute().playerRoute(addon, stream, url)) {
                                    popUpTo<PlayerRoute> { inclusive = true }
                                }
                            }
                        },
                        onBack = { navController.popBackStack() },
                    )
                }
            }
            TvTitleMenuOverlays(titleMenus)
        }
    }
}

private const val FadeMs = 160
