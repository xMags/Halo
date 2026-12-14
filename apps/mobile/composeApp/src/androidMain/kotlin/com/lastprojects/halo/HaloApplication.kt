package com.lastprojects.halo

import android.app.Application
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

/** Process-wide owner required by both WorkManager and the visible activity. */
class HaloApplication : Application() {
    internal lateinit var downloadRuntime: DeviceDownloadRuntime
        private set
    internal lateinit var backgroundDownloadPort: AndroidBackgroundDownloadPort
        private set
    internal lateinit var downloadStorage: AndroidDownloadStorage
        private set

    override fun onCreate() {
        super.onCreate()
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
