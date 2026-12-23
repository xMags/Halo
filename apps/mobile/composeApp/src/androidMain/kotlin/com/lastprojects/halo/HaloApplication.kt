package com.lastprojects.halo

import android.app.Activity
import android.app.Application
import android.os.Bundle
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import com.lastprojects.halo.auth.SystemEpochClock
import com.lastprojects.halo.downloads.AndroidBackgroundDownloadPort
import com.lastprojects.halo.downloads.AndroidDownloadRequestVault
import com.lastprojects.halo.downloads.AndroidDownloadStorage
import com.lastprojects.halo.downloads.DeviceDownloadRuntime
import com.lastprojects.halo.downloads.DownloadIndex
import com.lastprojects.halo.downloads.HttpDownloadPictureFetcher
import io.ktor.client.HttpClient
import io.ktor.client.engine.okhttp.OkHttp
import com.lastprojects.halo.downloads.downloadFileSystem
import com.lastprojects.halo.storage.AndroidPreferencesStore
import com.lastprojects.halo.ui.warmUpWebpDecoder

/** Process-wide owner required by both WorkManager and the visible activity. */
class HaloApplication : Application() {
    internal lateinit var downloadRuntime: DeviceDownloadRuntime
        private set
    internal lateinit var backgroundDownloadPort: AndroidBackgroundDownloadPort
        private set
    internal lateinit var downloadStorage: AndroidDownloadStorage
        private set

    /** Activities started and not yet stopped: above zero, Halo is on screen. */
    private var startedActivities = 0

    /** True while one of Halo's screens is visible. Main thread only. */
    internal val isOnScreen: Boolean get() = startedActivities > 0

    override fun onCreate() {
        super.onCreate()
        // First: nothing below, and no screen, may decode a picture before it.
        warmUpWebpDecoder()
        registerActivityLifecycleCallbacks(
            object : ActivityLifecycleCallbacks {
                override fun onActivityStarted(activity: Activity) {
                    startedActivities++
                }

                override fun onActivityStopped(activity: Activity) {
                    startedActivities = (startedActivities - 1).coerceAtLeast(0)
                }

                override fun onActivityCreated(activity: Activity, savedInstanceState: Bundle?) = Unit
                override fun onActivityResumed(activity: Activity) = Unit
                override fun onActivityPaused(activity: Activity) = Unit
                override fun onActivitySaveInstanceState(activity: Activity, outState: Bundle) = Unit
                override fun onActivityDestroyed(activity: Activity) = Unit
            },
        )
        val store = AndroidPreferencesStore(this)
        val vault = AndroidDownloadRequestVault(this)
        downloadStorage = AndroidDownloadStorage(this)
        backgroundDownloadPort = AndroidBackgroundDownloadPort(this)
        downloadRuntime = DeviceDownloadRuntime(
            index = DownloadIndex(store, vault),
            storage = downloadStorage,
            port = backgroundDownloadPort,
            vault = vault,
            clock = SystemEpochClock,
            scope = CoroutineScope(SupervisorJob() + Dispatchers.Default),
            fileSystem = downloadFileSystem(),
            pictureFetcher = HttpDownloadPictureFetcher(HttpClient(OkHttp)),
        )
    }
}
