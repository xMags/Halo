package com.lastprojects.halo.device

import io.ktor.client.HttpClient
import io.ktor.client.request.get
import io.ktor.client.statement.HttpResponse
import io.ktor.client.statement.bodyAsText
import io.ktor.http.isSuccess
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.serialization.KSerializer
import kotlinx.serialization.Serializable
import kotlinx.serialization.SerializationException
import com.lastprojects.halo.api.AddonEntry
import com.lastprojects.halo.api.AddonsResponse
import com.lastprojects.halo.api.CatalogResponse
import com.lastprojects.halo.api.HaloApiException
import com.lastprojects.halo.api.HaloBackend
import com.lastprojects.halo.api.HaloJson
import com.lastprojects.halo.api.LibraryItem
import com.lastprojects.halo.api.Manifest
import com.lastprojects.halo.api.MetaResponse
import com.lastprojects.halo.api.NextEpisodeResult
import com.lastprojects.halo.api.SettingsPayload
import com.lastprojects.halo.api.StreamsResult
import com.lastprojects.halo.api.SubtitlesResult
import com.lastprojects.halo.api.UserSettings
import com.lastprojects.halo.api.WatchState
import com.lastprojects.halo.api.isTurnedOff
import com.lastprojects.halo.browse.StreamRankingInput
import com.lastprojects.halo.auth.EpochClock
import kotlinx.serialization.json.JsonElement
import com.lastprojects.halo.people.Capabilities
import com.lastprojects.halo.people.IdLookup
import com.lastprojects.halo.people.PeopleAnswerException
import com.lastprojects.halo.people.PeopleSearch
import com.lastprojects.halo.people.PersonDetail
import com.lastprojects.halo.people.RouteAnswer
import com.lastprojects.halo.people.TmdbClient
import com.lastprojects.halo.people.TmdbKeys
import com.lastprojects.halo.people.lookupAnswer
import com.lastprojects.halo.people.peopleSearchAnswer
import com.lastprojects.halo.people.personAnswer
import com.lastprojects.halo.people.readIdLookup
import com.lastprojects.halo.people.readPeopleSearch
import com.lastprojects.halo.people.readPerson
import com.lastprojects.halo.people.stringOrNull
import com.lastprojects.halo.people.objectOrNull
import kotlin.uuid.ExperimentalUuidApi
import kotlin.uuid.Uuid

/** A stored document exists but cannot be read back; it is left untouched rather than overwritten. */
class DeviceDataException(collection: DeviceCollection) :
    Exception("The ${collection.name.lowercase()} saved on this phone could not be read.")

/**
 * Halo's backend for someone using it without an account: the contract
 * [com.lastprojects.halo.api.HaloClient] offers, answered on the phone. A Kotlin port
 * of `packages/core/src/device/deviceBackend.ts`, which the desktop app runs;
 * keep the two in step.
 *
 * Addons are asked directly through [AddonResolver] (the rules the API server
 * runs), and the addon list, library, watch history and settings are kept in
 * [store] under the server's validation and newest-wins rules. Errors are
 * [HaloApiException]s with the statuses the server would answer, so screens
 * handle both alike. There are no global addons on a phone.
 *
 * Writes to one collection run one at a time, each re-reading the stored
 * document first: the player reports progress on a timer and again on pause,
 * so two reports can overlap, and neither may overwrite the other.
 */
internal class DeviceBackend(
    private val http: HttpClient,
    private val store: DeviceStore,
    private val clock: EpochClock,
    private val resolver: AddonResolver = AddonResolver(http),
    /**
     * The viewer's own TMDB key, for people search, person pages and id
     * lookups (the server answers those with its own token). Read on each
     * call, so a key saved or removed in Settings applies at once; null (or no
     * usable key) turns the features off.
     */
    private val tmdbKeys: TmdbKeys? = null,
    /** TMDB's own client, which keeps no response cache (see [com.lastprojects.halo.people.tmdbHttpClient]). */
    private val tmdbHttp: HttpClient = http,
) : HaloBackend {
    private val locks = DeviceCollection.entries.associateWith { Mutex() }

    /** One client per key, so its caches live as long as the key does. */
    private var tmdb: Pair<String, TmdbClient>? = null
    private val tmdbLock = Mutex()

    /* ── Addons ─────────────────────────────────────────────────────────── */

    /**
     * A copy another installed add-on provides is marked as the server marks a
     * personal copy of an add-on for everyone, so screens treat both alike.
     */
    override suspend fun getAddons(): AddonsResponse {
        val addons = readAddons()
        val provided = providedIn(addons, turnedOffIds())
        val names = addons.associate { it.id to it.manifest.name }
        return AddonsResponse(
            global = emptyList(),
            user = addons.mapIndexed { index, addon ->
                val entry = addon.toEntry(index)
                val by = provided[addon.id]
                if (by == null) entry else entry.copy(providedGlobally = true, providedBy = names[by].orEmpty())
            },
        )
    }

    /**
     * The server's diff contract: kept URLs keep their id and manifest, new
     * URLs have their manifest fetched and validated all or nothing, and URLs
     * left out are removed.
     */
    override suspend fun putAddons(transportUrls: List<String>): List<AddonEntry> {
        addonUrlsProblem(transportUrls)?.let { throw apiError(400, it) }
        return exclusive(DeviceCollection.Addons) { replaceAddons(transportUrls) }
    }

    /**
     * Adds whichever of [transportUrls] are not installed, after the ones that
     * are, and says whether anything was added.
     *
     * The list is read and written under one lock. Reading it first and then
     * declaring the whole list with [putAddons] would drop an addon the user
     * installed in between, since a manifest fetch can take seconds.
     */
    suspend fun ensureAddons(transportUrls: List<String>): Boolean = exclusive(DeviceCollection.Addons) {
        val installed = readAddons().map { it.transportUrl }
        val missing = transportUrls.distinct().filterNot { it in installed }
        if (missing.isEmpty()) return@exclusive false
        val next = installed + missing
        addonUrlsProblem(next)?.let { throw apiError(400, it) }
        replaceAddons(next)
        true
    }

    /** The diff itself. The caller holds the addons lock. */
    private suspend fun replaceAddons(transportUrls: List<String>): List<AddonEntry> {
        val current = readAddons().associateBy { it.transportUrl }
        val fetched = when (val result = resolver.manifests(transportUrls.filterNot(current::containsKey))) {
            is ManifestsResult.Failed -> throw apiError(400, result.message)
            is ManifestsResult.Fetched -> result.manifests
        }
        val addedAt = clock.nowMs()
        val next = transportUrls.map { url ->
            current[url] ?: StoredAddon(newId(), url, fetched.getValue(url), hideCatalogs = false, addedAt = addedAt)
        }
        writeList(DeviceCollection.Addons, StoredAddon.serializer(), next)
        return next.mapIndexed { index, addon -> addon.toEntry(index) }
    }

    override suspend fun patchAddon(addonId: String, hideCatalogs: Boolean) {
        exclusive(DeviceCollection.Addons) {
            val addons = readAddons()
            if (addons.none { it.id == addonId }) throw apiError(404, "addon not found")
            val next = addons.map { if (it.id == addonId) it.copy(hideCatalogs = hideCatalogs) else it }
            writeList(DeviceCollection.Addons, StoredAddon.serializer(), next)
        }
    }

    /* ── Resolution ─────────────────────────────────────────────────────── */

    override suspend fun getCatalog(
        addonId: String,
        type: String,
        id: String,
        extra: Map<String, String>,
    ): CatalogResponse {
        if (addonId.isEmpty() || type.isEmpty() || id.isEmpty()) throw apiError(400, "addon, type and id are required")
        catalogExtraProblem(extra)?.let { throw apiError(400, it) }
        // A copy another add-on provides still answers by id, as the server
        // answers a personal copy of a global add-on: its catalogs are no
        // longer listed, but a screen holding an older list may still ask.
        val off = turnedOffIds()
        val entry = readAddons().firstOrNull { it.id == addonId && !isTurnedOff(it.id, it.manifest, off) }
            ?: throw apiError(403, "addon not installed")
        return try {
            resolver.catalog(entry.resolvable(), type, id, extra)
        } catch (cancellation: CancellationException) {
            throw cancellation
        } catch (failure: AddonRequestException) {
            // Here the addon is the server being asked, so its "slow down" is passed
            // on as is: Search gives a catalog that said so no second try at once.
            if (failure.status == 429) throw apiError(429, "addon rate limited")
            throw apiError(502, "catalog fetch failed")
        } catch (_: Exception) {
            throw apiError(502, "catalog fetch failed")
        }
    }

    override suspend fun getMeta(type: String, id: String): MetaResponse {
        if (type.isEmpty() || id.isEmpty()) throw apiError(400, "type and id are required")
        return resolver.metaWithCast(resolvableAddons(), type, id) ?: throw apiError(404, "no metadata found")
    }

    /**
     * [ranking] is not used here: the answer leaves [StreamsResult.rankedFor]
     * null, so the sources page ranks these streams itself with the same rule
     * a server would, and any `halo` an addon put on a stream is never trusted.
     */
    override suspend fun getStreams(type: String, videoId: String, ranking: StreamRankingInput): StreamsResult {
        if (type.isEmpty() || videoId.isEmpty()) throw apiError(400, "type and videoId are required")
        return resolver.streams(resolvableAddons(), type, videoId)
    }

    override suspend fun getNextEpisode(
        type: String,
        metaId: String,
        videoId: String,
        addonId: String?,
        bingeGroup: String?,
    ): NextEpisodeResult {
        if (type.isEmpty() || metaId.isEmpty() || videoId.isEmpty()) {
            throw apiError(400, "type, metaId and videoId are required")
        }
        // HaloClient leaves empty values out of the query, so the server never sees them.
        val addon = addonId?.takeIf { it.isNotEmpty() }
        val group = bingeGroup?.takeIf { it.isNotEmpty() }
        if (group != null && group.length > MaxBingeGroupLength) throw apiError(400, "bingeGroup too long")
        return resolver.nextEpisode(resolvableAddons(), type, metaId, videoId, addon, group, clock.nowMs())
            ?: throw apiError(404, "no metadata found")
    }

    override suspend fun getSubtitles(
        type: String,
        videoId: String,
        videoHash: String?,
        videoSize: Long?,
        filename: String?,
    ): SubtitlesResult {
        if (type.isEmpty() || videoId.isEmpty()) throw apiError(400, "type and videoId are required")
        // Same omissions as HaloClient's query string: empty values never reach the resolver.
        val query = SubtitleQuery(
            videoHash = videoHash?.takeIf { it.isNotEmpty() },
            videoSize = videoSize,
            filename = filename?.takeIf { it.isNotEmpty() },
        )
        subtitleQueryProblem(query)?.let { throw apiError(400, it) }
        return resolver.subtitles(resolvableAddons(), type, videoId, query)
    }

    /** Straight from the addon's host: there is no server here to proxy through. */
    /* ── People and lookups ─────────────────────────────────────────────── */

    /** People search and id lookups work while a key is saved that TMDB has not refused; magnets need an account. */
    override suspend fun getCapabilities(): Capabilities {
        val usable = tmdbClient() != null
        return Capabilities(people = usable, lookup = usable, magnets = false, magnetsCachedOnly = true)
    }

    override suspend fun searchPeople(query: String): PeopleSearch =
        people({ peopleSearchAnswer(it, query) }) { readPeopleSearch(it) }

    override suspend fun getPerson(tmdbId: Long): PersonDetail =
        people({ personAnswer(it, tmdbId.toString(), clock::nowMs) }) { readPerson(it) }

    override suspend fun lookup(source: String, id: String): IdLookup =
        people({ lookupAnswer(it, source, id) }) { readIdLookup(it) }

    /** The route's answer as the server would give it: its body read on 200, else the same [HaloApiException]. */
    private suspend fun <T> people(answer: suspend (TmdbClient) -> RouteAnswer, read: (JsonElement) -> T): T {
        val client = tmdbClient() ?: throw apiError(404, "not_available")
        val result = answer(client)
        if (result.status != 200) throw apiError(result.status, result.body.objectOrNull()?.get("error").stringOrNull() ?: "lookup failed")
        return try {
            read(result.body)
        } catch (_: PeopleAnswerException) {
            throw apiError(502, "lookup failed")
        }
    }

    private suspend fun tmdbClient(): TmdbClient? {
        val keys = tmdbKeys ?: return null
        val credential = keys.usableCredential() ?: return null
        return tmdbLock.withLock {
            tmdb?.takeIf { it.first == credential.value }?.second
                ?: TmdbClient(tmdbHttp, credential, clock::nowMs, onRefused = { keys.markRefused(credential) }).also {
                    tmdb = credential.value to it
                }
        }
    }

    override suspend fun openSubtitleFile(url: String): HttpResponse {
        val response = http.get(url)
        if (!response.status.isSuccess()) {
            response.bodyAsText()
            throw apiError(502, "subtitle fetch failed")
        }
        return response
    }

    /* ── Library, watch history, settings ───────────────────────────────── */

    /** Everything stored, tombstones included, as the server answers. */
    override suspend fun getLibrary(): List<LibraryItem> = readList(DeviceCollection.Library, LibraryItem.serializer())

    override suspend fun putLibrary(items: List<LibraryItem>): List<LibraryItem> {
        items.firstNotNullOfOrNull(::libraryItemProblem)?.let { throw apiError(400, it) }
        return exclusive(DeviceCollection.Library) {
            val merged = mergeLibrary(readList(DeviceCollection.Library, LibraryItem.serializer()), items)
            writeList(DeviceCollection.Library, LibraryItem.serializer(), merged)
            merged
        }
    }

    /** Removed rows stay stored, so the removal outlasts stale copies, but are never returned, as on the server. */
    override suspend fun getWatchStates(): List<WatchState> =
        liveWatchStates(readList(DeviceCollection.WatchStates, WatchState.serializer()))

    /**
     * Every stored row, removal tombstones included: what moving into an
     * account must send, so a removal made here outlasts the account's older copy.
     */
    suspend fun getStoredWatchStates(): List<WatchState> =
        readList(DeviceCollection.WatchStates, WatchState.serializer())

    override suspend fun putWatchStates(states: List<WatchState>): List<WatchState> {
        states.firstNotNullOfOrNull(::watchStateProblem)?.let { throw apiError(400, it) }
        return exclusive(DeviceCollection.WatchStates) {
            val merged = mergeWatchStates(readList(DeviceCollection.WatchStates, WatchState.serializer()), states)
            writeList(DeviceCollection.WatchStates, WatchState.serializer(), merged)
            liveWatchStates(merged)
        }
    }

    override suspend fun getSettings(): SettingsPayload = readSettings() ?: SettingsPayload(UserSettings.Empty, 0)

    /** Stored only when strictly newer than what is there; answers whatever is stored afterwards. */
    override suspend fun putSettings(value: UserSettings, updatedAt: Long): SettingsPayload {
        settingsProblem(value, updatedAt)?.let { throw apiError(400, it) }
        return exclusive(DeviceCollection.Settings) {
            val stored = readSettings()
            if (stored != null && updatedAt <= stored.updatedAt) return@exclusive stored
            val next = SettingsPayload(value, updatedAt)
            store.write(
                DeviceCollection.Settings,
                HaloJson.encodeToString(SettingsDocument.serializer(), SettingsDocument(DocumentVersion, next.value, next.updatedAt)),
            )
            next
        }
    }

    /* ── Internals ──────────────────────────────────────────────────────── */

    private suspend fun <T> exclusive(collection: DeviceCollection, task: suspend () -> T): T =
        locks.getValue(collection).withLock { task() }

    private fun readAddons(): List<StoredAddon> = readList(DeviceCollection.Addons, StoredAddon.serializer())

    /**
     * The installed add-ons without those the viewer turned off
     * (UserSettings.disabledAddons) and those another one in use provides.
     */
    private fun inUseAddons(): List<StoredAddon> {
        val off = turnedOffIds()
        val addons = readAddons()
        val provided = providedIn(addons, off)
        return addons.filterNot { isTurnedOff(it.id, it.manifest, off) || it.id in provided }
    }

    private fun turnedOffIds(): Set<String> = readSettings()?.value?.disabledAddons.orEmpty()

    private fun providedIn(addons: List<StoredAddon>, off: Set<String>): Map<String, String> =
        providedAddons(addons.map { ProvidingCandidate(it.id, it.transportUrl, it.manifest, isTurnedOff(it.id, it.manifest, off)) })

    private fun resolvableAddons(): List<ResolvableAddon> = inUseAddons().map { it.resolvable() }

    private fun <T> readList(collection: DeviceCollection, serializer: KSerializer<T>): List<T> {
        val raw = store.read(collection) ?: return emptyList()
        val document = try {
            HaloJson.decodeFromString(ListDocument.serializer(serializer), raw)
        } catch (_: SerializationException) {
            throw DeviceDataException(collection)
        } catch (_: IllegalArgumentException) {
            throw DeviceDataException(collection)
        }
        if (document.version != DocumentVersion) throw DeviceDataException(collection)
        return document.items
    }

    private fun <T> writeList(collection: DeviceCollection, serializer: KSerializer<T>, items: List<T>) {
        store.write(collection, HaloJson.encodeToString(ListDocument.serializer(serializer), ListDocument(DocumentVersion, items)))
    }

    private fun readSettings(): SettingsPayload? {
        val raw = store.read(DeviceCollection.Settings) ?: return null
        val document = try {
            HaloJson.decodeFromString(SettingsDocument.serializer(), raw)
        } catch (_: SerializationException) {
            throw DeviceDataException(DeviceCollection.Settings)
        } catch (_: IllegalArgumentException) {
            throw DeviceDataException(DeviceCollection.Settings)
        }
        if (document.version != DocumentVersion) throw DeviceDataException(DeviceCollection.Settings)
        return SettingsPayload(document.value, document.updatedAt)
    }

    @OptIn(ExperimentalUuidApi::class)
    private fun newId(): String = Uuid.random().toString()

    private companion object {
        const val DocumentVersion = 1
    }
}

@Serializable
internal data class StoredAddon(
    val id: String,
    val transportUrl: String,
    val manifest: Manifest,
    val hideCatalogs: Boolean,
    val addedAt: Long,
) {
    fun resolvable() = ResolvableAddon(id, transportUrl, manifest)

    /** Wire shape, with hidden catalogs stripped as the server strips them. */
    fun toEntry(position: Int) = AddonEntry(
        id = id,
        transportUrl = transportUrl,
        manifest = if (hideCatalogs) manifest.copy(catalogs = emptyList()) else manifest,
        position = position,
        hideCatalogs = hideCatalogs,
    )
}

@Serializable
private data class ListDocument<T>(val version: Int, val items: List<T>)

@Serializable
private data class SettingsDocument(val version: Int, val value: UserSettings, val updatedAt: Long)

/** The error the server would answer with, so callers handle both alike. */
private fun apiError(status: Int, message: String) = HaloApiException(status, message)
