package com.lastprojects.halo.tv

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import coil3.compose.setSingletonImageLoaderFactory
import com.lastprojects.halo.PlatformDependencies
import com.lastprojects.halo.auth.builtInServerUrl
import com.lastprojects.halo.rememberAppSession
import com.lastprojects.halo.tv.signin.TvSignInScreen
import com.lastprojects.halo.tv.kit.LocalTvFocusTracker
import com.lastprojects.halo.tv.kit.TvFocusTracker
import com.lastprojects.halo.tv.kit.TvKitGallery
import com.lastprojects.halo.tv.player.TvAudioOutput
import com.lastprojects.halo.tv.player.TvDolbyVisionSources
import com.lastprojects.halo.tv.player.TvPlaybackEngines
import com.lastprojects.halo.tv.player.TvPlaybackPreferences
import com.lastprojects.halo.ui.HaloColors
import com.lastprojects.halo.ui.HaloTheme
import com.lastprojects.halo.ui.haloImageLoader

private enum class TvScreen { SignIn, Shell }

/** The TV app's root: the shared session root under TV screens. */
@Composable
internal fun TvApp(
    dependencies: PlatformDependencies,
    /** The TV's sound output, for surround passthrough. */
    audioOutput: TvAudioOutput,
    /** What this TV learned about Dolby Vision sources it shows wrongly. */
    dolbyVision: TvDolbyVisionSources,
    /** The TV's player: mpv, or the second engine for the files it takes. */
    engines: TvPlaybackEngines,
    /** Closes the app; the TV root confirms first. */
    onExitApp: () -> Unit,
    /** Debug builds only: opens the TV kit gallery instead of the app. */
    showKitGallery: Boolean = false,
) {
    // Installed above every screen: Coil resolves the singleton loader lazily
    // on the first request, so this only has to run before any art is composed.
    setSingletonImageLoaderFactory { context ->
        haloImageLoader(context, dependencies.imageCacheDirectory)
    }
    val focusTracker = remember { TvFocusTracker() }
    HaloTheme {
        CompositionLocalProvider(LocalTvFocusTracker provides focusTracker) {
            if (showKitGallery) TvKitGallery() else TvRoot(dependencies, audioOutput, dolbyVision, engines, onExitApp)
        }
    }
}

@Composable
private fun TvRoot(
    dependencies: PlatformDependencies,
    audioOutput: TvAudioOutput,
    dolbyVision: TvDolbyVisionSources,
    engines: TvPlaybackEngines,
    onExitApp: () -> Unit,
) {
    var screen by remember { mutableStateOf(TvScreen.SignIn) }
    // The device's, not the account's: it outlives every session.
    val playbackPreferences = remember { TvPlaybackPreferences(dependencies.keyValueStore) }
    val session = rememberAppSession(
        dependencies = dependencies,
        isShowingSignIn = { screen == TvScreen.SignIn },
        onEnterApp = { screen = TvScreen.Shell },
        onLeaveApp = { screen = TvScreen.SignIn },
    )
    Box(Modifier.fillMaxSize().background(HaloColors.Background)) {
        if (!session.restored) return@Box
        when (screen) {
            TvScreen.SignIn -> {
                val controller = session.sessionController
                val serverUrl = remember(controller) {
                    dependencies.initialServerUrl.takeIf { it != PlatformDependencies.DefaultServerUrl }
                        ?: controller.storedServerUrl()
                        ?: builtInServerUrl
                        ?: ""
                }
                TvSignInScreen(
                    dependencies = dependencies,
                    localAuthenticator = controller,
                    serverUrl = serverUrl,
                    notice = session.loginNotice,
                    onDeviceSession = controller::establishDeviceSession,
                    onContinueWithoutAccount = { controller.continueWithoutAccount() },
                )
            }
            // Null for the frame between a sign-out landing in session state
            // and the collector moving the screen to sign-in.
            TvScreen.Shell -> session.graph?.let { graph ->
                TvShell(
                    graph = graph,
                    playback = session.playback,
                    playerSurface = dependencies.nativePlayerSurface,
                    playerSystem = dependencies.playerSystemPort,
                    playbackPreferences = playbackPreferences,
                    audioOutput = audioOutput,
                    dolbyVision = dolbyVision,
                    engines = engines,
                    onSignOut = { session.sessionController.signOut() },
                    onSignIn = { session.sessionController.startSignIn() },
                    onExitApp = onExitApp,
                )
            }
        }
    }
}
