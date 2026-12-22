package com.lastprojects.halo.tv

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.lifecycle.lifecycleScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import com.lastprojects.halo.AndroidActivityHosts
import com.lastprojects.halo.AndroidNativePlayerSurface
import com.lastprojects.halo.AndroidPlayerPort
import com.lastprojects.halo.downloads.NoDownloadStorage
import com.lastprojects.halo.player.DeviceVideoDecoders
import com.lastprojects.halo.player.Media3PlayerHost
import com.lastprojects.halo.player.Media3PlayerPort
import com.lastprojects.halo.player.MpvProfile
import com.lastprojects.halo.player.NoVideoFrameSource
import com.lastprojects.halo.storage.AndroidPreferencesStore
import com.lastprojects.halo.tv.player.PassthroughFormat
import com.lastprojects.halo.tv.player.SoundStart
import com.lastprojects.halo.tv.player.TvAudioOutput
import com.lastprojects.halo.tv.player.TvDisplaySettle
import com.lastprojects.halo.tv.player.TvDolbyVisionSources
import com.lastprojects.halo.tv.player.TvEngineSurface
import com.lastprojects.halo.tv.player.TvPlaybackEngines
import com.lastprojects.halo.tv.player.TvPlaybackPreferences

/**
 * The TV entry point, listed by TV launchers (`LEANBACK_LAUNCHER`) while phone
 * launchers list [com.lastprojects.halo.MainActivity]. It builds the same dependencies
 * as the phone with three differences: no browser sign-in (a TV signs in with
 * a code or a password), no download storage (the TV has no Downloads), and no
 * scrub-preview frames (a second decoder is a risk on TV chips).
 *
 * Like the phone activity it declares configChanges in the manifest, so the
 * mpv core survives a configuration change instead of being recreated.
 */
class TvActivity : ComponentActivity() {

    private lateinit var hosts: AndroidActivityHosts
    private var media3Host: Media3PlayerHost? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        // The player is built here, before any screen, so the decoding
        // setting is read straight from the device's store.
        val deviceStore = AndroidPreferencesStore(applicationContext)
        val hardwareDecoding = TvPlaybackPreferences.hardwareDecodingIn(deviceStore)
        hosts = AndroidActivityHosts(this, playerProfile = if (hardwareDecoding) MpvProfile.Tv else MpvProfile.TvSoftware)
        val dolbyVision = TvDolbyVisionSources(
            store = deviceStore,
            setup = dolbyVisionSetup(hardwareDecoding),
            showAsIs = { hosts.playerHost.showDolbyVisionAsIs() },
            hardwareDecoding = hardwareDecoding,
            secondEngineAllowed = { TvPlaybackPreferences.secondPlayerIn(deviceStore) },
        )
        // The second engine, for the files mpv was seen to show wrongly here;
        // mpv plays everything else. The session drives both through one port.
        val secondEngine = Media3PlayerHost(applicationContext)
        media3Host = secondEngine
        val engines = TvPlaybackEngines(
            mpvHost = hosts.playerHost,
            mpv = AndroidPlayerPort(hosts.playerHost),
            media3Host = secondEngine,
            media3 = Media3PlayerPort(secondEngine),
            chooser = dolbyVision,
        )
        val dependencies = hosts.dependencies(
            intent = intent,
            downloadStorage = NoDownloadStorage,
            videoFrameSource = NoVideoFrameSource,
            playerPort = engines,
            playerEvents = engines.events,
            nativePlayerSurface = TvEngineSurface(AndroidNativePlayerSurface(hosts.playerHost), secondEngine, engines),
        )

        // Debug-only, like every launch extra: any app can start this activity.
        val showKitGallery = hosts.diagnosticsEnabled && intent?.getBooleanExtra("tvKitGallery", false) == true
        // The same device-local store as the setting above: what this TV's
        // sound output failed to start is never synced.
        val audioOutput = TvAudioOutput(applicationContext, hosts.playerHost, deviceStore)
        // Before any screen, so every load asks it for its passthrough list.
        hosts.playerHost.passthroughForLoad = audioOutput
        // The second engine asks the same output what it may send on untouched.
        secondEngine.soundPolicy = audioOutput.secondEngine
        // Its files start once the display has taken their rate and the sound output is back.
        secondEngine.startHold = TvDisplaySettle(this, deviceStore, audioOutput, lifecycleScope)
        // A file whose Dolby sound this output takes starts in the second
        // engine at once, rather than in mpv only to be handed over.
        // Its picture comes from the hardware decoder only, as in a hand-over.
        if (hardwareDecoding) {
            engines.soundStart = object : SoundStart {
                override fun startsHere(url: String, hint: PassthroughFormat?) = audioOutput.secondEngine.startsFileHere(url, hint)
                override fun frameRateFor(url: String) = audioOutput.secondEngine.sources.frameRateFor(url)
            }
        }
        // The codec lists, read once each and slow to read (about 150 ms on a
        // TV box): read now, off the main thread, so neither the first source
        // list nor the first file waits on them there. Bound to the activity.
        lifecycleScope.launch(Dispatchers.IO) {
            DeviceVideoDecoders.current
            dolbyVision.prefetchDecoders()
            secondEngine.prefetchDecoders()
            audioOutput.secondEngine.prefetchDecoders()
        }
        setContent {
            TvApp(dependencies, audioOutput = audioOutput, dolbyVision = dolbyVision, engines = engines, onExitApp = { finish() }, showKitGallery = showKitGallery)
        }
    }

    override fun onDestroy() {
        // The second engine first: it holds no core of the mpv host's.
        media3Host?.close()
        if (::hosts.isInitialized) hosts.close()
        super.onDestroy()
    }

    /**
     * What decides whether the engine can process a Dolby Vision picture
     * here: this install of the app (its time changes with every update) and
     * whether the video chip decodes. A change of either may change the
     * answer, so what was learned under the old one is forgotten.
     */
    private fun dolbyVisionSetup(hardwareDecoding: Boolean): String {
        val installed = runCatching { packageManager.getPackageInfo(packageName, 0).lastUpdateTime }.getOrDefault(0L)
        return "app:$installed;hardware:$hardwareDecoding"
    }
}
