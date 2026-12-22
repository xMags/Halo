package com.lastprojects.halo

import androidx.compose.ui.window.ComposeUIViewController
import kotlin.experimental.ExperimentalNativeApi
import kotlin.native.Platform
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import com.lastprojects.halo.auth.SystemEpochClock
import com.lastprojects.halo.downloads.DeviceDownloadRuntime
import com.lastprojects.halo.downloads.DownloadIndex
import com.lastprojects.halo.downloads.HttpDownloadPictureFetcher
import io.ktor.client.HttpClient
import io.ktor.client.engine.darwin.Darwin
import com.lastprojects.halo.downloads.HaloIosBackgroundDownloadHost
import com.lastprojects.halo.downloads.HaloIosDownloadNotificationRoutes
import com.lastprojects.halo.downloads.IosBackgroundDownloadPort
import com.lastprojects.halo.downloads.IosDownloadRequestVault
import com.lastprojects.halo.auth.IosKeychainStorage
import com.lastprojects.halo.downloads.IosDownloadStorage
import com.lastprojects.halo.player.IosVideoFrameSource
import com.lastprojects.halo.storage.IosUserDefaultsStore
import platform.Foundation.NSCachesDirectory
import platform.Foundation.NSSearchPathForDirectoriesInDomains
import platform.Foundation.NSUserDomainMask
import platform.UIKit.UIDevice
import platform.UIKit.UIViewController

/** The server this build signs in to, for the Swift host's launch default. */
fun builtInServerUrl(): String = PlatformDependencies.DefaultServerUrl

/**
 * Caches, not Documents: iOS excludes this directory from iCloud/iTunes backup
 * and may purge it under storage pressure, which is exactly right for
 * re-fetchable poster art.
 */
private fun imageCacheDirectory(): String {
    val caches = NSSearchPathForDirectoriesInDomains(NSCachesDirectory, NSUserDomainMask, true)
        .first() as String
    return "$caches/halo-images"
}

private fun subtitleCacheDirectory(): String {
    val caches = NSSearchPathForDirectoriesInDomains(NSCachesDirectory, NSUserDomainMask, true)
        .first() as String
    return "$caches/halo-subtitles"
}

@OptIn(ExperimentalNativeApi::class)
fun MainViewController(
    authHost: HaloIosAuthHost,
    playerHost: HaloIosPlayerHost,
    playerSystemHost: HaloIosPlayerSystemHost,
    backgroundDownloadHost: HaloIosBackgroundDownloadHost,
    downloadNotificationRoutes: HaloIosDownloadNotificationRoutes,
    initialServerUrl: String,
    mediaHttpBase: String,
    mediaLocalBase: String,
    resetPersistedSession: Boolean,
): UIViewController {
    val authAdapter = IosAuthHostAdapter(authHost)
    val playerEventBridge = IosPlayerEventBridge()
    playerHost.setEventSink(playerEventBridge)
    val authEventBridge = IosAuthEventBridge()
    authHost.setAuthEventSink(authEventBridge)
    val keyValueStore = IosUserDefaultsStore()
    val downloadStorage = IosDownloadStorage()
    val downloadVault = IosDownloadRequestVault(backgroundDownloadHost)
    val downloadRuntime = DeviceDownloadRuntime(
        index = DownloadIndex(keyValueStore, downloadVault),
        storage = downloadStorage,
        port = IosBackgroundDownloadPort(backgroundDownloadHost),
        vault = downloadVault,
        clock = SystemEpochClock,
        scope = CoroutineScope(SupervisorJob() + Dispatchers.Default),
        pictureFetcher = HttpDownloadPictureFetcher(HttpClient(Darwin)),
    )
    val dependencies = PlatformDependencies(
        authConfigSource = authAdapter,
        nativeHostRequests = authAdapter,
        secureStorage = IosKeychainStorage(),
        keyValueStore = keyValueStore,
        deviceName = UIDevice.currentDevice.name,
        imageCacheDirectory = imageCacheDirectory(),
        subtitleCacheDirectory = subtitleCacheDirectory(),
        // Documents, not Caches: the system purges Caches, and downloaded media
        // is the one thing here that cannot be fetched again on demand. The
        // port marks the directory as excluded from backup for the same reason.
        downloadStorage = downloadStorage,
        downloadRuntime = downloadRuntime,
        // Whether the Kotlin framework itself was linked debug. Taken from the
        // binary rather than plumbed down from Swift so the host cannot pass
        // the wrong answer, and so a release framework has no way to say yes.
        diagnosticsEnabled = Platform.isDebugBinary,
        oidcSessionPort = IosOidcSessionPort(authHost),
        browserSignIn = IosBrowserSignIn(authHost),
        playerPort = IosPlayerHostAdapter(playerHost),
        playerSystemPort = IosPlayerSystemPort(playerSystemHost),
        systemBarsPort = IosSystemBarsPort(playerSystemHost),
        videoFrameSource = IosVideoFrameSource,
        playerEvents = playerEventBridge.events,
        authEvents = authEventBridge.events,
        openDownloadsEvents = downloadNotificationRoutes.openDownloadsEvents,
        playDownloadEvents = downloadNotificationRoutes.playDownloadEvents,
        nativePlayerSurface = IosNativePlayerSurface(playerHost),
        nativeHostDiagnostics = IosNativeHostDiagnostics(authHost, playerHost),
        initialServerUrl = initialServerUrl,
        mediaHttpBase = mediaHttpBase,
        mediaLocalBase = mediaLocalBase,
        resetPersistedSession = resetPersistedSession,
        // Every XCUITest suite sets HALO_RESET_SESSION, and each relaunch that
        // drops it keeps HALO_SERVER_URL; a normal launch carries neither.
        automationLaunch = Platform.isDebugBinary &&
            (initialServerUrl != PlatformDependencies.DefaultServerUrl || resetPersistedSession),
    )
    return ComposeUIViewController {
        HaloApp(dependencies = dependencies)
    }
}
