package com.lastprojects.halo

import io.ktor.client.HttpClient
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.launch
import com.lastprojects.halo.api.HaloBackend
import com.lastprojects.halo.api.HaloClient
import com.lastprojects.halo.auth.EpochClock
import com.lastprojects.halo.auth.SystemEpochClock
import com.lastprojects.halo.auth.TokenProvider
import com.lastprojects.halo.browse.AddonsRepository
import com.lastprojects.halo.browse.BackendSearchSources
import com.lastprojects.halo.browse.AllowanceRepository
import com.lastprojects.halo.browse.BrowseRepository
import com.lastprojects.halo.browse.SearchEngine
import com.lastprojects.halo.browse.PosterProbe
import com.lastprojects.halo.cache.HaloKey
import com.lastprojects.halo.cache.QueryCache
import com.lastprojects.halo.device.AccountBackend
import com.lastprojects.halo.device.AddonResolver
import com.lastprojects.halo.device.DefaultAddonUrls
import com.lastprojects.halo.device.DeviceBackend
import com.lastprojects.halo.device.PlatformDeviceStore
import com.lastprojects.halo.device.clearMovedDeviceData
import com.lastprojects.halo.device.moveRecordsIntoAccount
import com.lastprojects.halo.downloads.AddonDownloadSubtitles
import com.lastprojects.halo.magnets.ReadyMagnet
import com.lastprojects.halo.people.Capabilities
import com.lastprojects.halo.people.SessionCapabilities
import com.lastprojects.halo.player.PlaybackGate
import com.lastprojects.halo.player.StatusVideoProbe
import com.lastprojects.halo.people.TmdbKeySaveResult
import com.lastprojects.halo.people.TmdbKeys
import com.lastprojects.halo.people.saveTmdbKey
import com.lastprojects.halo.people.tmdbHttpClient
import com.lastprojects.halo.downloads.DeviceDownloadRuntime
import com.lastprojects.halo.downloads.DownloadStoragePort
import com.lastprojects.halo.player.StreamVideoHasher
import com.lastprojects.halo.player.SubtitleFileCache
import com.lastprojects.halo.storage.KeyValueStore
import com.lastprojects.halo.storage.LineSpeedStore
import com.lastprojects.halo.storage.SearchHistoryStore
import com.lastprojects.halo.storage.SubtitleChoiceStore
import com.lastprojects.halo.storage.PlaybackPreferencesStore
import com.lastprojects.halo.storage.VideoFitModeStore
import com.lastprojects.halo.sync.AccountRepository
import com.lastprojects.halo.sync.LibraryRepository
import com.lastprojects.halo.sync.SettingsRepository
import com.lastprojects.halo.sync.WatchStateRepository
import kotlin.time.Instant
import kotlinx.datetime.TimeZone
import kotlinx.datetime.toLocalDateTime

/** What a session's screens are answered from. */
internal sealed interface SessionMode {
    /** A signed-in account on a Halo server. */
    data class Account(
        val serverUrl: String,
        val tokens: TokenProvider,
        val onUnauthorized: suspend () -> Unit,
    ) : SessionMode

    /** Halo without an account: the addons are asked directly and everything is kept on the phone. */
    data object Device : SessionMode
}

/**
 * Everything a session needs, built once per session and thrown away with it.
 *
 * The lifetime is the point. The cache holds one user's collections and the
 * client holds one server's base URL, so both are wrong the moment either
 * changes — and the change is not always visible in session *state*, since
 * two users on the same server produce an equal one. Rebuilding on
 * `SessionController.sessionGeneration` is what keeps a signed-in user from
 * inheriting the previous one's library, and what keeps the phone's own data
 * apart from an account's.
 *
 * Dependencies are passed down through composable parameters rather than a
 * CompositionLocal: a local would resolve at runtime and read as available
 * everywhere, while a parameter is checked by the compiler and navigable by
 * the IDE.
 */
internal class SessionGraph(
    mode: SessionMode,
    private val deviceStore: PlatformDeviceStore,
    keyValueStore: KeyValueStore,
    subtitleCacheDirectory: String,
    downloadRuntime: DeviceDownloadRuntime,
    downloadStorage: DownloadStoragePort,
    /**
     * The viewer's own TMDB key, kept on the phone across sessions. Only Halo
     * without an account uses it: an account's server has its own token.
     */
    val tmdbKeys: TmdbKeys,
    /** What the account's other screens call this device. */
    deviceName: String,
    private val clock: EpochClock = SystemEpochClock,
) {
    /**
     * Outlives every screen: an in-flight fetch must survive navigating away
     * so the next reader joins it instead of starting over. Supervised so one
     * failed request cannot cancel the rest.
     */
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Default)

    /**
     * Plain client on purpose — [HaloClient] serializes and deserializes
     * itself, so content negotiation would only add a second opinion about
     * how to decode addon payloads that must stay lenient.
     */
    private val httpClient = HttpClient()

    /** TMDB's own client: the viewer's key may be in its URLs, so it keeps no response cache. */
    private val tmdbHttp = tmdbHttpClient()

    /** Account-only calls (who is signed in); null without an account. */
    val accountClient: HaloClient? = when (mode) {
        is SessionMode.Account -> HaloClient(mode.serverUrl, mode.tokens, httpClient, mode.onUnauthorized)
        SessionMode.Device -> null
    }

    /** The phone's own backend, which only Halo without an account uses. */
    private val deviceBackend: DeviceBackend? =
        if (accountClient == null) DeviceBackend(httpClient, deviceStore, clock, tmdbKeys = tmdbKeys, tmdbHttp = tmdbHttp) else null

    /**
     * What every screen asks: the account's server, with the account's own
     * addons asked from the phone, or the phone itself without an account.
     */
    val backend: HaloBackend = accountClient?.let { client ->
        // Read at each lookup, long after construction, so settings is set by then.
        AccountBackend(client, httpClient, clock, disabledAddons = { settings.current().disabledAddons })
    } ?: checkNotNull(deviceBackend)

    val signedIn: Boolean
        get() = accountClient != null

    val cache = QueryCache(scope, clock)

    val settings = SettingsRepository(backend, cache, keyValueStore, clock)
    val addons = AddonsRepository(backend, cache, settings)
    val account = AccountRepository(accountClient, cache)
    val browse = BrowseRepository(backend, cache, addons)
    val library = LibraryRepository(backend, cache, clock)
    val watchStates = WatchStateRepository(backend, cache, clock)

    /**
     * Hashes a source over range requests so subtitle results match the exact
     * file. Shares the session's HTTP client: it talks to the source host, not
     * to Halo, and needs none of the client's auth or base URL.
     */
    val videoHasher = StreamVideoHasher(httpClient)

    /** Asks image hosts which search results have artwork; talks to them, not to Halo. */
    val posterProbe = PosterProbe(httpClient)

    /** Reads an add-on's manifest on this device before it is installed, for the add-ons page's preview. */
    internal val addonPreviews = AddonResolver(httpClient)

    /** Asks a play link whether a debrid add-on answered with a status clip; talks to the source, not to Halo. */
    val statusVideoProbe = StatusVideoProbe(httpClient)
    val subtitleFiles = SubtitleFileCache(backend, subtitleCacheDirectory)

    /** People search, id lookups and magnets, as this session offers them; without an account it follows the TMDB key. */
    val capabilities = SessionCapabilities(scope, backend::getCapabilities, if (accountClient == null) tmdbKeys.status else null)

    /** What the plan still plays, on a server that counts it. */
    val allowance = AllowanceRepository(accountClient, cache, ::knownCapabilities)

    /** Asks the server before its own links play, on a server with playback rules. */
    val playbackGate = PlaybackGate(
        scope = scope,
        capabilities = ::knownCapabilities,
        send = accountClient?.let { client -> client::reportPlayback },
        device = deviceName,
    )

    /** What the server offers; an answer that failed before is asked for again, for the next time. */
    private suspend fun knownCapabilities(): Capabilities {
        capabilities.refreshIfFailed()
        return capabilities.settled()
    }

    /** Checks a pasted TMDB key with TMDB and keeps it on the phone when TMDB takes it. */
    suspend fun saveTmdbKey(pasted: String): TmdbKeySaveResult = saveTmdbKey(tmdbHttp, tmdbKeys, pasted)

    /** The session's clock, for screens that time something themselves (a magnet's polling limit). */
    fun nowMs(): Long = clock.nowMs()

    /** The last pasted magnet that came back ready, offered on its title page. */
    val readyMagnet = ReadyMagnet()

    /**
     * Tells the account's server to forget a magnet request (Cancel on its
     * card). Runs for the session, not the screen, so leaving Search right
     * after Cancel does not abort it. Best effort: the server drops stale
     * requests on its own.
     */
    fun forgetMagnetRequest(id: String) {
        val client = accountClient ?: return
        scope.launch {
            try {
                client.forgetMagnet(id)
            } catch (cancellation: CancellationException) {
                throw cancellation
            } catch (_: Exception) {
                // Nothing to do: see above.
            }
        }
    }

    val searchEngine = SearchEngine(
        sources = BackendSearchSources(
            backend = backend,
            addons = addons::effective,
            capabilities = capabilities::settled,
            posterProbe = posterProbe,
        ),
        clock = clock,
        currentYear = { Instant.fromEpochMilliseconds(clock.nowMs()).toLocalDateTime(TimeZone.currentSystemDefault()).year },
    )

    /**
     * Device-owned and application-scoped. This graph contributes only its
     * subtitle lookup while the session exists.
     */
    val downloads = downloadRuntime
    private val detachDownloadSubtitles = downloads.bindSubtitleSource(
        AddonDownloadSubtitles(backend, videoHasher, settings, downloadStorage),
    )

    /**
     * Device-local, so they are not per-user the way the cache is; they are
     * rebuilt with the graph only because their in-memory state is read at
     * construction and would otherwise go stale against the store.
     */
    val searchHistory = SearchHistoryStore(keyValueStore)
    val subtitleChoices = SubtitleChoiceStore(keyValueStore, clock)
    val videoFitMode = VideoFitModeStore(keyValueStore)

    /** Resume and skip length on this device. */
    val playbackPreferences = PlaybackPreferencesStore(keyValueStore)

    /** This device's measured line speed, which the player writes and the sources pages rank by. */
    val lineSpeed = LineSpeedStore(keyValueStore)

    private val _addonsNotMoved = MutableStateFlow<List<String>>(emptyList())

    /**
     * Names of addons from Halo without an account that the account refused
     * on sign-in because their manifest did not load. The rest of the phone's
     * data moved; these stay on the phone and are tried again on each start.
     */
    val addonsNotMoved: StateFlow<List<String>> = _addonsNotMoved

    init {
        val client = accountClient
        val device = deviceBackend
        when {
            device != null -> scope.launch { seedDefaultAddons(device) }
            client != null && deviceStore.hasProfile() -> scope.launch { moveDeviceData(client) }
        }
    }

    /**
     * Halo without an account always has the built-in addons (Cinemeta,
     * OpenSubtitles, The Movie Database) so it is not empty. Any missing one
     * is added after the phone's own on every start: a first run may have had
     * no network, and a later build may add to the list. They cannot be
     * removed in this mode, so this never undoes a choice.
     */
    private suspend fun seedDefaultAddons(device: DeviceBackend) {
        try {
            // One step on the backend, not a read here and a whole-list save
            // after it: an addon the user installs meanwhile must survive.
            if (device.ensureAddons(DefaultAddonUrls)) cache.invalidate(HaloKey.Addons)
        } catch (cancellation: CancellationException) {
            throw cancellation
        } catch (_: Exception) {
            // Best effort: the next start tries again.
        }
    }

    /**
     * Moves what Halo without an account kept on the phone into the account,
     * then clears it from the phone. Any failure keeps the phone's copy, and
     * the next signed-in start tries again; every step is safe to repeat.
     */
    private suspend fun moveDeviceData(account: HaloClient) {
        val notMoved = try {
            val device = DeviceBackend(httpClient, deviceStore, clock)
            val notMoved = moveRecordsIntoAccount(device, account)
            // Only after everything has moved: until then the phone keeps the only copy.
            clearMovedDeviceData(device, deviceStore, notMoved)
            notMoved
        } catch (cancellation: CancellationException) {
            throw cancellation
        } catch (_: Exception) {
            return
        }
        listOf(HaloKey.Library, HaloKey.WatchStates, HaloKey.Settings, HaloKey.Addons).forEach { cache.invalidate(it) }
        _addonsNotMoved.value = notMoved.map { it.name }
    }

    /**
     * Ends the session's work and its connections. Cancelling the scope also
     * kills anything the cache still has in flight, which is the intent: those
     * requests carry the outgoing session's token and their results would land
     * in a cache nobody reads.
     */
    fun close() {
        detachDownloadSubtitles()
        scope.cancel()
        httpClient.close()
        tmdbHttp.close()
    }
}
