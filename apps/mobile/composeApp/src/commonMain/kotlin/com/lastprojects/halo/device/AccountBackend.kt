package com.lastprojects.halo.device

import io.ktor.client.HttpClient
import io.ktor.client.request.get
import io.ktor.client.statement.HttpResponse
import io.ktor.client.statement.bodyAsText
import io.ktor.http.isSuccess
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.async
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import com.lastprojects.halo.api.AddonEntry
import com.lastprojects.halo.api.AddonsResponse
import com.lastprojects.halo.api.CatalogResponse
import com.lastprojects.halo.api.HaloApiException
import com.lastprojects.halo.api.HaloBackend
import com.lastprojects.halo.api.HaloClient
import com.lastprojects.halo.api.MetaResponse
import com.lastprojects.halo.api.NextEpisodeResult
import com.lastprojects.halo.api.ServerAddons
import com.lastprojects.halo.api.StreamsResult
import com.lastprojects.halo.api.SubtitlesResult
import com.lastprojects.halo.api.isTurnedOff
import com.lastprojects.halo.auth.EpochClock
import com.lastprojects.halo.browse.StreamRankingInput
import com.lastprojects.halo.people.Capabilities

/**
 * Halo's backend for a signed-in account: the server answers everything,
 * except that the account's own addons are asked from this device, over the
 * viewer's own connection, and never by the server.
 *
 * The server keeps the addon list, so it follows the account to other
 * devices. For catalogs, title pages, streams, subtitles and the next episode
 * the server is asked about the addons for everyone only
 * ([ServerAddons.Global]) and this device asks the account's own through
 * [AddonResolver], with the rules the server would have run over both:
 * - streams and subtitles: both at once, the server's addons first; the
 *   merged streams are left unranked, so the sources page ranks them all
 *   together by the one shared rule;
 * - a title page: the server's answer wins, the own addons' only when no
 *   addon for everyone knows the title;
 * - the next episode: found by the server, the matching stream asked of the
 *   own addon that served the current one.
 * A personal copy of an addon for everyone is never asked here: the server's
 * copy stands in for it, as it does on the server. A subtitle file one of the
 * own addons listed is fetched from its host directly, as without an account;
 * any other still comes through the server's guarded proxy.
 *
 * It splits only for a server whose capabilities name `ownAddonsOnDevice`;
 * any other server is asked for everything, as before. Until both the
 * capabilities and the addon list are known it is also asked for everything,
 * so an own addon is never left out. The addon list is the one the server last
 * answered through this backend; saving a list forgets it until the next one.
 */
internal class AccountBackend(
    private val client: HaloClient,
    private val http: HttpClient,
    private val clock: EpochClock,
    private val resolver: AddonResolver = AddonResolver(http),
    /**
     * The add-ons the viewer turned off (UserSettings.disabledAddons), read
     * at each lookup: their own among them are not asked here. The server
     * leaves out the ones for everyone itself.
     */
    private val disabledAddons: suspend () -> Set<String> = { emptySet() },
) : HaloBackend by client {
    private class Plan(val split: Boolean, val own: List<ResolvableAddon>)

    private val state = Mutex()
    private val learning = Mutex()
    private var serverSplits: Boolean? = null
    private var own: List<ResolvableAddon>? = null

    /** Bumped when a saved list makes the known one stale, so an older answer cannot bring it back. */
    private var listGeneration = 0L

    /** Subtitle files the own addons listed, newest last; bounded. */
    private val ownSubtitleUrls = LinkedHashSet<String>()

    // The addon list and capabilities pass through, and are learnt on the way.

    override suspend fun getAddons(): AddonsResponse {
        val generation = state.withLock { listGeneration }
        val answer = client.getAddons()
        learnAddons(answer, generation)
        return answer
    }

    override suspend fun putAddons(transportUrls: List<String>): List<AddonEntry> {
        forgetList()
        try {
            return client.putAddons(transportUrls)
        } finally {
            // An answer to a request started before the save is stale too.
            forgetList()
        }
    }

    override suspend fun getCapabilities(): Capabilities {
        val answer = client.getCapabilities()
        state.withLock { serverSplits = answer.ownAddonsOnDevice }
        return answer
    }

    // Resolution.

    override suspend fun getCatalog(
        addonId: String,
        type: String,
        id: String,
        extra: Map<String, String>,
    ): CatalogResponse {
        val addon = plan().own.firstOrNull { it.id == addonId }
            ?: return client.getCatalog(addonId, type, id, extra)
        catalogExtraProblem(extra)?.let { throw HaloApiException(400, it) }
        return try {
            resolver.catalog(addon, type, id, extra)
        } catch (cancellation: CancellationException) {
            throw cancellation
        } catch (failure: AddonRequestException) {
            // As without an account: the addon's "slow down" is passed on, so
            // Search gives that catalog no second try at once.
            if (failure.status == 429) throw HaloApiException(429, "addon rate limited")
            throw HaloApiException(502, "catalog fetch failed")
        } catch (_: Exception) {
            throw HaloApiException(502, "catalog fetch failed")
        }
    }

    override suspend fun getMeta(type: String, id: String): MetaResponse {
        val plan = plan()
        if (!plan.split) return client.getMeta(type, id)
        val own = plan.own.filter { it.manifest.supportsResource("meta", type, id) }
        if (own.isEmpty()) return client.getMeta(type, id, ServerAddons.Global)
        // Both at once; the server's addons come first, as they would on the
        // server, so its answer wins whenever it has one.
        return coroutineScope {
            val here = async { settle { resolver.metaWithCast(own, type, id) } }
            val server = settle { client.getMeta(type, id, ServerAddons.Global) }
            server.getOrNull() ?: here.await().getOrNull() ?: throw server.exceptionOrNull()!!
        }
    }

    override suspend fun getStreams(type: String, videoId: String, ranking: StreamRankingInput): StreamsResult {
        val plan = plan()
        if (!plan.split) return client.getStreams(type, videoId, ranking)
        val own = plan.own.filter { it.manifest.supportsResource("stream", type, videoId) }
        if (own.isEmpty()) return client.getStreams(type, videoId, ranking, ServerAddons.Global)
        return coroutineScope {
            val here = async { settle { resolver.streams(own, type, videoId) } }
            // Signed in, the server is the one everything depends on: its
            // failure is the request's, as it always was.
            val server = client.getStreams(type, videoId, ranking, ServerAddons.Global)
            val mine = here.await().getOrNull() ?: StreamsResult()
            // Unranked: the sources page ranks every addon's streams together.
            StreamsResult(server.results + mine.results, server.errors + mine.errors, rankedFor = null, notice = server.notice)
        }
    }

    override suspend fun getSubtitles(
        type: String,
        videoId: String,
        videoHash: String?,
        videoSize: Long?,
        filename: String?,
    ): SubtitlesResult {
        val plan = plan()
        if (!plan.split) return client.getSubtitles(type, videoId, videoHash, videoSize, filename)
        val own = plan.own.filter { it.manifest.supportsResource("subtitles", type, videoId) }
        if (own.isEmpty()) {
            return client.getSubtitles(type, videoId, videoHash, videoSize, filename, ServerAddons.Global)
        }
        val query = SubtitleQuery(videoHash, videoSize, filename)
        subtitleQueryProblem(query)?.let { throw HaloApiException(400, it) }
        return coroutineScope {
            val here = async { settle { resolver.subtitles(own, type, videoId, query) } }
            val server = client.getSubtitles(type, videoId, videoHash, videoSize, filename, ServerAddons.Global)
            val mine = here.await().getOrNull() ?: SubtitlesResult()
            rememberSubtitles(mine)
            server.copy(results = server.results + mine.results, errors = server.errors + mine.errors)
        }
    }

    override suspend fun openSubtitleFile(url: String): HttpResponse {
        val listedByOwn = state.withLock { url in ownSubtitleUrls }
        if (!listedByOwn) return client.openSubtitleFile(url)
        val response = http.get(url)
        if (!response.status.isSuccess()) {
            response.bodyAsText()
            throw HaloApiException(502, "subtitle fetch failed")
        }
        return response
    }

    override suspend fun getNextEpisode(
        type: String,
        metaId: String,
        videoId: String,
        addonId: String?,
        bingeGroup: String?,
    ): NextEpisodeResult {
        val plan = plan()
        if (!plan.split) return client.getNextEpisode(type, metaId, videoId, addonId, bingeGroup)
        // The addon that served the current stream, when it is one of the own
        // addons: only this device may ask it for the next stream.
        val served = addonId?.takeIf { it.isNotEmpty() }?.let { id -> plan.own.firstOrNull { it.id == id } }
        val answer = try {
            if (served != null) {
                client.getNextEpisode(type, metaId, videoId, null, null, ServerAddons.Global)
            } else {
                client.getNextEpisode(type, metaId, videoId, addonId, bingeGroup, ServerAddons.Global)
            }
        } catch (missing: HaloApiException) {
            // No addon for everyone knows the title: the own ones may, and
            // answer the whole question themselves.
            if (missing.status != 404 || plan.own.none { it.manifest.supportsResource("meta", type, metaId) }) {
                throw missing
            }
            return resolver.nextEpisode(plan.own, type, metaId, videoId, addonId, bingeGroup, clock.nowMs())
                ?: throw missing
        }
        val next = answer.video ?: return answer
        if (served == null || bingeGroup.isNullOrEmpty() ||
            !served.manifest.supportsResource("stream", type, next.id)
        ) {
            return answer
        }
        // Best effort: an addon that fails falls back to the picker, as on the server.
        val streams = settle { resolver.streams(listOf(served), type, next.id) }.getOrNull()
        val stream = streams?.results?.flatMap { it.streams }?.firstOrNull { it.behaviorHints?.bingeGroup == bingeGroup }
        return NextEpisodeResult(next, stream, answer.notice)
    }

    // The plan.

    /** What [planIgnoringChoices] answers, without the own add-ons the viewer turned off. */
    private suspend fun plan(): Plan {
        val plan = planIgnoringChoices()
        val off = disabledAddons()
        if (off.isEmpty()) return plan
        return Plan(plan.split, plan.own.filterNot { isTurnedOff(it.id, it.manifest, off) })
    }

    private suspend fun planIgnoringChoices(): Plan {
        current()?.let { return it }
        // One request learns what is missing; the others wait for it.
        learning.withLock {
            current()?.let { return it }
            val (splits, generation) = state.withLock { serverSplits to listGeneration }
            coroutineScope {
                val capabilities = if (splits == null) async { settle { client.getCapabilities() } } else null
                val addons = async { settle { client.getAddons() } }
                capabilities?.await()?.getOrNull()?.let { answer ->
                    state.withLock { serverSplits = answer.ownAddonsOnDevice }
                }
                addons.await().getOrNull()?.let { learnAddons(it, generation) }
            }
        }
        // A fact that could not be learnt asks the server for everything this
        // time; the next request asks again.
        return current() ?: Plan(false, emptyList())
    }

    /** The plan when both facts are known, or null. */
    private suspend fun current(): Plan? = state.withLock {
        when {
            serverSplits == false -> Plan(false, emptyList())
            serverSplits == true && own != null -> Plan(true, own.orEmpty())
            else -> null
        }
    }

    private suspend fun learnAddons(answer: AddonsResponse, generation: Long) {
        state.withLock {
            if (generation == listGeneration) own = askedHere(answer)
        }
    }

    private suspend fun forgetList() {
        state.withLock {
            listGeneration += 1
            own = null
        }
    }

    private suspend fun rememberSubtitles(answer: SubtitlesResult) {
        state.withLock {
            for (subtitle in answer.results.flatMap { it.subtitles }) {
                ownSubtitleUrls.remove(subtitle.url)
                ownSubtitleUrls.add(subtitle.url)
            }
            while (ownSubtitleUrls.size > MaxRememberedSubtitles) ownSubtitleUrls.remove(ownSubtitleUrls.first())
        }
    }

    companion object {
        private const val MaxRememberedSubtitles = 512

        /**
         * The own addons this device asks, from a list the server answered:
         * every own entry with an address, except personal copies of addons
         * for everyone.
         */
        internal fun askedHere(addons: AddonsResponse): List<ResolvableAddon> =
            addons.user.mapNotNull { entry ->
                val url = entry.transportUrl
                if (entry.providedGlobally || url == null) null else ResolvableAddon(entry.id, url, entry.manifest)
            }
    }
}

/** [block]'s answer or failure; a cancellation still cancels. */
private suspend fun <T> settle(block: suspend () -> T): Result<T> = try {
    Result.success(block())
} catch (cancellation: CancellationException) {
    throw cancellation
} catch (failure: Exception) {
    Result.failure(failure)
}
