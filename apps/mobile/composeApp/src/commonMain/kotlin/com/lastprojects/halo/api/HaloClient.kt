package com.lastprojects.halo.api

import io.ktor.client.HttpClient
import io.ktor.client.request.header
import io.ktor.client.request.parameter
import io.ktor.client.request.request
import io.ktor.client.request.setBody
import io.ktor.client.statement.HttpResponse
import io.ktor.client.statement.bodyAsText
import io.ktor.client.statement.readRawBytes
import io.ktor.http.ContentType
import io.ktor.http.HttpHeaders
import io.ktor.http.HttpMethod
import io.ktor.http.HttpStatusCode
import io.ktor.http.contentType
import io.ktor.http.encodeURLPathPart
import io.ktor.http.isSuccess
import kotlinx.datetime.TimeZone
import kotlinx.serialization.KSerializer
import kotlinx.serialization.SerializationException
import kotlinx.serialization.builtins.ListSerializer
import kotlinx.serialization.builtins.serializer
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import com.lastprojects.halo.auth.TokenProvider
import com.lastprojects.halo.browse.StreamRankingInput
import com.lastprojects.halo.browse.normalizeRankingInput
import com.lastprojects.halo.browse.rankingQueryValue
import com.lastprojects.halo.magnets.MagnetAnswerException
import com.lastprojects.halo.magnets.MagnetRequest
import com.lastprojects.halo.magnets.isMagnetId
import com.lastprojects.halo.magnets.readMagnet
import com.lastprojects.halo.people.Capabilities
import com.lastprojects.halo.people.IdLookup
import com.lastprojects.halo.people.PeopleAnswerException
import com.lastprojects.halo.people.PeopleSearch
import com.lastprojects.halo.people.PersonDetail
import com.lastprojects.halo.people.readCapabilities
import com.lastprojects.halo.people.readIdLookup
import com.lastprojects.halo.people.readPeopleSearch
import com.lastprojects.halo.people.readPerson

/**
 * The server answered with a non-success status. Transport failures are not
 * this type: they surface as the HTTP client's own exceptions. A 401 here is
 * one that survived a successful refresh, which leaves the session intact.
 */
class HaloApiException(
    val status: Int,
    message: String,
    /** The server's own words for a refusal of the account's plan. */
    val notice: PlaybackNotice? = null,
) : Exception(message)

/** A success response could not be decoded into the endpoint's public contract. */
class MalformedResponseException : Exception("Halo returned an invalid response.")

/** The server definitively rejected the session's refresh, which ended the session. */
class SessionRejectedException : Exception("Your session is no longer valid. Sign in again.")

/**
 * Typed client for the Halo API.
 *
 * Holds no auth state: every request draws a bearer token from [TokenProvider],
 * and a 401 buys exactly one forced refresh and retry. Only a refresh the
 * server definitively rejects invokes [onUnauthorized], which is bound to the
 * session generation that created this client. A 401 that survives a
 * successful refresh does not end the session: the server can briefly refuse
 * a token the identity provider has just issued (after a signing-key rotation,
 * until its cached key set refreshes), and signing out there would also revoke
 * the refresh token on every device that hit it. That 401 surfaces as a
 * [HaloApiException] instead, and the next request tries again. Concurrent
 * requests are safe because refreshing is single-flight beneath the provider
 * and the session authority serializes rejection callbacks.
 *
 * `GET /auth/config` is deliberately absent: it is public, is called before a
 * server is even chosen, and is already owned by the auth layer's config
 * source. Everything here requires a session.
 */
class HaloClient(
    baseUrl: String,
    private val tokens: TokenProvider,
    private val httpClient: HttpClient,
    private val onUnauthorized: suspend () -> Unit = {},
) : HaloBackend {
    val baseUrl: String = baseUrl.trimEnd('/')

    /** The authenticated user including admin status; drives admin-only UI. */
    suspend fun getMe(): Me = request(HttpMethod.Get, "/auth/me", Me.serializer())

    /** Global (admin-managed) addons plus the caller's own, each ordered by position. */
    override suspend fun getAddons(): AddonsResponse =
        request(HttpMethod.Get, "/addons", AddonsResponse.serializer())

    /**
     * Declares the caller's own addon list, array order being priority. Only
     * transport URLs are sent — the server fetches and validates each manifest
     * itself and applies the list as a diff, so unchanged entries keep their ids.
     */
    override suspend fun putAddons(transportUrls: List<String>): List<AddonEntry> = request(
        HttpMethod.Put,
        "/addons",
        ListSerializer(AddonEntry.serializer()),
        body = HaloJson.encodeToString(ListSerializer(String.serializer()), transportUrls),
    )

    /** Per-addon knobs on the caller's own entries (currently catalog visibility). */
    override suspend fun patchAddon(addonId: String, hideCatalogs: Boolean) {
        exchange(
            HttpMethod.Patch,
            "/addons/${addonId.encodeURLPathPart()}",
            body = HaloJson.encodeToString(AddonPatch.serializer(), AddonPatch(hideCatalogs)),
        )
    }

    /**
     * One catalog, resolved server-side. [addonId] is the opaque [AddonEntry.id];
     * clients never address an addon by transport URL, which can embed secrets.
     */
    override suspend fun getCatalog(
        addonId: String,
        type: String,
        id: String,
        extra: Map<String, String>,
    ): CatalogResponse = request(
        HttpMethod.Get,
        "/catalog",
        CatalogResponse.serializer(),
        query = mapOf("addon" to addonId, "type" to type, "id" to id) + extra,
    ).withoutActions() // Filtered here too: the server may pass addon actions through.

    /** First effective addon that can describe this type/id wins; 404 when none can. */
    override suspend fun getMeta(type: String, id: String): MetaResponse = getMeta(type, id, ServerAddons.All)

    /** [getMeta], asking the server for [addons] only. */
    suspend fun getMeta(type: String, id: String, addons: ServerAddons): MetaResponse = request(
        HttpMethod.Get,
        "/meta",
        MetaResponse.serializer(),
        query = mapOf("type" to type, "id" to id) + addons.query(),
    )

    /**
     * Fans out to every effective addon; playable streams grouped by addon,
     * ranked by the server for [ranking]. Unknown values are left out, which
     * the server reads as unknown, and the answer records what it was asked
     * for so a reader whose ranking has since changed ranks it itself.
     */
    override suspend fun getStreams(type: String, videoId: String, ranking: StreamRankingInput): StreamsResult =
        getStreams(type, videoId, ranking, ServerAddons.All)

    /** [getStreams], asking the server for [addons] only. */
    suspend fun getStreams(
        type: String,
        videoId: String,
        ranking: StreamRankingInput,
        addons: ServerAddons,
    ): StreamsResult {
        val rankedFor = normalizeRankingInput(ranking)
        val query = buildMap {
            put("type", type)
            put("videoId", videoId)
            if (rankedFor.lineMbps > 0) put("lineMbps", rankingQueryValue(rankedFor.lineMbps))
            if (rankedFor.runtimeSeconds > 0) put("runtimeSeconds", rankingQueryValue(rankedFor.runtimeSeconds))
            putAll(addons.query())
        }
        val answer = try {
            request(HttpMethod.Get, "/streams", StreamsResult.serializer(), query = query)
        } catch (refusal: HaloApiException) {
            // Held back by the plan is an answer, not a failure: other addons may still have it.
            StreamsResult(notice = refusal.notice ?: throw refusal)
        }
        return answer.withoutActions().copy(rankedFor = rankedFor)
    }

    /**
     * The episode following [videoId] plus, when the addon that served the
     * current stream still exists, that episode's stream with the same
     * bingeGroup — Stremio's binge-continuation rule of exact group equality
     * from the same addon only.
     */
    override suspend fun getNextEpisode(
        type: String,
        metaId: String,
        videoId: String,
        addonId: String?,
        bingeGroup: String?,
    ): NextEpisodeResult = getNextEpisode(type, metaId, videoId, addonId, bingeGroup, ServerAddons.All)

    /** [getNextEpisode], asking the server for [addons] only. */
    suspend fun getNextEpisode(
        type: String,
        metaId: String,
        videoId: String,
        addonId: String?,
        bingeGroup: String?,
        addons: ServerAddons,
    ): NextEpisodeResult = request(
        HttpMethod.Get,
        "/next-episode",
        NextEpisodeResult.serializer(),
        query = buildMap {
            put("type", type)
            put("metaId", metaId)
            put("videoId", videoId)
            // Empty values are left out, as the desktop's client does: a source
            // no addon offered (a pasted magnet's file) has an empty addon id.
            addonId?.takeIf { it.isNotEmpty() }?.let { put("addon", it) }
            bingeGroup?.takeIf { it.isNotEmpty() }?.let { put("bingeGroup", it) }
            putAll(addons.query())
        },
    ).withoutActions()

    /**
     * External subtitles from every subtitle-capable addon. Passing
     * [videoHash]/[videoSize] is what turns guesswork into exact matches, so
     * callers should compute them whenever the source allows it.
     */
    override suspend fun getSubtitles(
        type: String,
        videoId: String,
        videoHash: String?,
        videoSize: Long?,
        filename: String?,
    ): SubtitlesResult = getSubtitles(type, videoId, videoHash, videoSize, filename, ServerAddons.All)

    /** [getSubtitles], asking the server for [addons] only. */
    suspend fun getSubtitles(
        type: String,
        videoId: String,
        videoHash: String?,
        videoSize: Long?,
        filename: String?,
        addons: ServerAddons,
    ): SubtitlesResult = request(
        HttpMethod.Get,
        "/subtitles",
        SubtitlesResult.serializer(),
        query = buildMap {
            put("type", type)
            put("videoId", videoId)
            videoHash?.let { put("videoHash", it) }
            videoSize?.let { put("videoSize", it.toString()) }
            filename?.let { put("filename", it) }
            putAll(addons.query())
        },
    )

    /** Includes tombstones (`removedAt` set) so removals sync instead of resurrecting. */
    override suspend fun getLibrary(): List<LibraryItem> =
        request(HttpMethod.Get, "/library", ListSerializer(LibraryItem.serializer()))

    /** Batched upsert; the response is the caller's full library after merging. */
    override suspend fun putLibrary(items: List<LibraryItem>): List<LibraryItem> = request(
        HttpMethod.Put,
        "/library",
        ListSerializer(LibraryItem.serializer()),
        body = HaloJson.encodeToString(ListSerializer(LibraryItem.serializer()), items),
    )

    override suspend fun getWatchStates(): List<WatchState> =
        request(HttpMethod.Get, "/watch-state", ListSerializer(WatchState.serializer()))

    /**
     * Batched upsert applied last-write-wins per row; the response is the
     * caller's full watch state after merging, not just the rows sent.
     */
    override suspend fun putWatchStates(states: List<WatchState>): List<WatchState> = request(
        HttpMethod.Put,
        "/watch-state",
        ListSerializer(WatchState.serializer()),
        body = HaloJson.encodeToString(ListSerializer(WatchState.serializer()), states),
    )

    override suspend fun getSettings(): SettingsPayload =
        request(HttpMethod.Get, "/settings", SettingsPayload.serializer())

    /** Last-write-wins: the server keeps whichever payload carries the newer timestamp. */
    override suspend fun putSettings(value: UserSettings, updatedAt: Long): SettingsPayload = request(
        HttpMethod.Put,
        "/settings",
        SettingsPayload.serializer(),
        body = HaloJson.encodeToString(SettingsPayload.serializer(), SettingsPayload(value, updatedAt)),
    )

    /**
     * URL that fetches [target] through the API's proxy. The server does not
     * origin-allowlist; it authenticates the request and rejects targets
     * resolving to private or reserved addresses, re-validating every redirect.
     */
    fun proxyUrl(target: String): String = "$baseUrl/addon-proxy?url=${target.encodeUriComponent()}"

    /**
     * Opens an authenticated proxy response without buffering its body.
     *
     * Subtitle files can be several megabytes, so their caller streams this
     * response to disk. A URL already pointing at this server's proxy is used
     * as-is, which prevents nested proxy URLs after route restoration.
     */
    suspend fun getAddonProxyResponse(target: String): HttpResponse {
        val url = if (isOwnAddonProxyUrl(target)) target else proxyUrl(target)
        var response = executeUrl(HttpMethod.Get, url, token = tokens.accessToken())
        if (response.status == HttpStatusCode.Unauthorized) {
            response.bodyAsText()
            val refreshed = tokens.refreshAccessToken() ?: rejectSession()
            response = executeUrl(HttpMethod.Get, url, token = refreshed)
        }
        if (!response.status.isSuccess()) {
            val text = response.bodyAsText()
            throw HaloApiException(
                response.status.value,
                errorMessage(text) ?: "HTTP ${response.status.value} from /addon-proxy",
            )
        }
        return response
    }

    /** Subtitle files come through the server's proxy, which applies its address guard. */
    override suspend fun openSubtitleFile(url: String): HttpResponse = getAddonProxyResponse(url)

    /**
     * What this server offers beyond the shared contract. A server without the
     * route (404) offers none of it, a definitive answer; any other failure
     * throws, so the caller reads everything as off for now and asks again later.
     */
    override suspend fun getCapabilities(): Capabilities = try {
        peopleAnswer { readCapabilities(json(HttpMethod.Get, "/capabilities")) }
    } catch (missing: HaloApiException) {
        if (missing.status == 404) Capabilities.None else throw missing
    }

    /** What the account may still play; with [videoId], also why that video cannot play now. */
    suspend fun getAllowance(videoId: String?): Allowance {
        val query = buildMap {
            put("tz", deviceTimeZone())
            videoId?.let { put("videoId", it) }
        }
        return readAllowance(json(HttpMethod.Get, "/allowance", query = query))
    }

    /** Asks to play one of the server's own links, or says how its playback goes. */
    suspend fun reportPlayback(report: PlaybackReport): PlaybackVerdict = readPlaybackVerdict(
        json(
            HttpMethod.Post,
            "/playback",
            body = HaloJson.encodeToString(JsonObject.serializer(), playbackReportBody(report)),
            query = mapOf("tz" to deviceTimeZone()),
        ),
    )

    override suspend fun searchPeople(query: String): PeopleSearch {
        val q = query.trim()
        if (q.length < 2 || q.length > 120) throw HaloApiException(400, "q must be 2 to 120 characters")
        return peopleAnswer { readPeopleSearch(json(HttpMethod.Get, "/people/search", query = mapOf("q" to q))) }
    }

    override suspend fun getPerson(tmdbId: Long): PersonDetail {
        if (tmdbId <= 0) throw HaloApiException(400, "tmdbId must be a positive whole number")
        return peopleAnswer { readPerson(json(HttpMethod.Get, "/people/$tmdbId")) }
    }

    override suspend fun lookup(source: String, id: String): IdLookup {
        val valid = when (source) {
            "tvdb" -> TvdbIdShape.matches(id)
            "imdb" -> ImdbLookupShape.matches(id)
            else -> false
        }
        if (!valid) throw HaloApiException(400, "not a $source id")
        return peopleAnswer { readIdLookup(json(HttpMethod.Get, "/lookup", query = mapOf("source" to source, "id" to id))) }
    }

    /**
     * Hands a pasted magnet to the server: only its info hash (and its name,
     * for showing) leave the phone, never a tracker. Play links in the answer
     * are rebuilt on this client's own server.
     */
    suspend fun addMagnet(infoHash: String, name: String?): MagnetRequest {
        if (!InfoHashShape.matches(infoHash)) throw HaloApiException(400, "infoHash must be 40 lower-case hex characters")
        val fields = mutableMapOf<String, JsonElement>("infoHash" to JsonPrimitive(infoHash))
        if (!name.isNullOrEmpty()) fields["name"] = JsonPrimitive(name)
        return magnet(json(HttpMethod.Post, "/magnets", body = HaloJson.encodeToString(JsonObject.serializer(), JsonObject(fields))))
    }

    suspend fun getMagnet(id: String): MagnetRequest {
        if (!isMagnetId(id)) throw HaloApiException(400, "not a magnet request id")
        return magnet(json(HttpMethod.Get, "/magnets/$id"))
    }

    /** Stops and forgets a magnet request (a download under way is cancelled). */
    suspend fun forgetMagnet(id: String) {
        if (!isMagnetId(id)) throw HaloApiException(400, "not a magnet request id")
        exchange(HttpMethod.Delete, "/magnets/$id")
    }

    /** An answer the strict people readers refuse is a malformed response, as a DTO that fails to decode is. */
    private inline fun <T> peopleAnswer(read: () -> T): T = try {
        read()
    } catch (_: PeopleAnswerException) {
        throw MalformedResponseException()
    }

    private fun magnet(value: JsonElement): MagnetRequest = try {
        readMagnet(value, baseUrl)
    } catch (_: MagnetAnswerException) {
        throw MalformedResponseException()
    }

    /** A success body as JSON, for answers read by the strict readers rather than decoded into DTOs. */
    private suspend fun json(
        method: HttpMethod,
        path: String,
        body: String? = null,
        query: Map<String, String> = emptyMap(),
    ): JsonElement {
        val text = exchange(method, path, body, query)
        return try {
            StrictJson.parseToJsonElement(text)
        } catch (_: SerializationException) {
            throw MalformedResponseException()
        }
    }

    private suspend fun <T> request(
        method: HttpMethod,
        path: String,
        serializer: KSerializer<T>,
        body: String? = null,
        query: Map<String, String> = emptyMap(),
    ): T {
        val text = exchange(method, path, body, query)
        return try {
            HaloJson.decodeFromString(serializer, text)
        } catch (_: SerializationException) {
            throw MalformedResponseException()
        } catch (_: IllegalArgumentException) {
            throw MalformedResponseException()
        }
    }

    /**
     * Runs one request, spending a single forced refresh if the first attempt
     * comes back 401, and returns the success body. Only a rejected refresh
     * ends the session; a 401 that survives the retry is thrown as an ordinary
     * [HaloApiException] (see the class comment).
     */
    private suspend fun exchange(
        method: HttpMethod,
        path: String,
        body: String? = null,
        query: Map<String, String> = emptyMap(),
    ): String {
        val response = send(method, path, body, query)
        val text = response.bodyAsText()
        if (!response.status.isSuccess()) {
            throw HaloApiException(
                response.status.value,
                errorMessage(text) ?: "HTTP ${response.status.value} from $path",
                notice = noticeOf(text),
            )
        }
        return text
    }

    /** One request under the 401 policy above, with the final response unread. */
    private suspend fun send(
        method: HttpMethod,
        path: String,
        body: String? = null,
        query: Map<String, String> = emptyMap(),
    ): HttpResponse {
        var response = execute(method, path, body, query, tokens.accessToken())
        if (response.status == HttpStatusCode.Unauthorized) {
            response.bodyAsText()
            val refreshed = tokens.refreshAccessToken() ?: rejectSession()
            response = execute(method, path, body, query, refreshed)
        }
        return response
    }

    /**
     * The account's profile picture as image bytes, or null when it has none
     * (or the server keeps no pictures). Ask only when [Me.avatarVersion]
     * names one. Bounded, because the bytes are decoded on the device.
     *
     * [version] goes in the address: the server lets clients keep the picture
     * for an hour, and an HTTP cache (iOS's URLSession keeps one) would
     * otherwise answer a new fingerprint with the old picture.
     */
    suspend fun getAvatar(version: String): ByteArray? {
        val response = send(HttpMethod.Get, "/auth/avatar", query = mapOf("v" to version))
        if (response.status == HttpStatusCode.NotFound) return null
        if (!response.status.isSuccess()) {
            throw HaloApiException(
                response.status.value,
                errorMessage(response.bodyAsText()) ?: "HTTP ${response.status.value} from /auth/avatar",
            )
        }
        val bytes = response.readRawBytes()
        if (bytes.isEmpty() || bytes.size > MaxAvatarBytes) throw MalformedResponseException()
        return bytes
    }

    /** Exactly one callback for this request, and only when the refresh itself was rejected. */
    private suspend fun rejectSession(): Nothing {
        onUnauthorized()
        throw SessionRejectedException()
    }

    private suspend fun execute(
        method: HttpMethod,
        path: String,
        body: String?,
        query: Map<String, String>,
        token: String?,
    ): HttpResponse = httpClient.request("$baseUrl$path") {
        this.method = method
        token?.let { header(HttpHeaders.Authorization, "Bearer $it") }
        query.forEach { (name, value) -> parameter(name, value) }
        if (body != null) {
            contentType(ContentType.Application.Json)
            setBody(body)
        }
    }

    private suspend fun executeUrl(method: HttpMethod, url: String, token: String?): HttpResponse =
        httpClient.request(url) {
            this.method = method
            token?.let { header(HttpHeaders.Authorization, "Bearer $it") }
        }

    private fun isOwnAddonProxyUrl(url: String): Boolean {
        val endpoint = "$baseUrl/addon-proxy"
        return url == endpoint || url.startsWith("$endpoint?")
    }

    /** Error bodies are `{"error": ...}`; anything else falls back to the status. */
    private fun errorMessage(body: String): String? = try {
        HaloJson.parseToJsonElement(body).jsonObject["error"]?.jsonPrimitive?.content
    } catch (_: SerializationException) {
        null
    } catch (_: IllegalArgumentException) {
        null
    }

    private fun noticeOf(body: String): PlaybackNotice? = try {
        readPlaybackNotice((HaloJson.parseToJsonElement(body) as? JsonObject)?.get("notice"))
    } catch (_: SerializationException) {
        null
    }
}

/** The server counts days where the viewer is. */
private fun deviceTimeZone(): String = TimeZone.currentSystemDefault().id

private val TvdbIdShape = Regex("""^\d{1,10}$""")
private val ImdbLookupShape = Regex("""^(?:tt|nm)\d{1,10}$""")
private val InfoHashShape = Regex("""^[0-9a-f]{40}$""")

/** The server caps a stored picture at ~512 KB; anything far beyond that is not one. */
private const val MaxAvatarBytes = 1024 * 1024

private const val HexDigits = "0123456789ABCDEF"

/** Characters JavaScript's encodeURIComponent leaves alone besides alphanumerics. */
private const val UnreservedPunctuation = "-_.!~*'()"

/**
 * Percent-encodes a value exactly as `encodeURIComponent` does.
 *
 * Ktor's query encoder is close but escapes more than JavaScript's — `.`
 * becomes `%2E`, for instance. Both forms decode to the same target, so this
 * is not a correctness fix; it keeps every Halo client emitting one canonical
 * proxy URL for a given asset, so anything keyed on the URL string (image
 * caches most of all) sees a hit rather than two spellings of one resource.
 */
internal fun String.encodeUriComponent(): String = buildString {
    for (byte in this@encodeUriComponent.encodeToByteArray()) {
        val code = byte.toInt() and 0xFF
        val char = code.toChar()
        val unreserved = char in 'A'..'Z' || char in 'a'..'z' || char in '0'..'9' ||
            char in UnreservedPunctuation
        if (unreserved) {
            append(char)
        } else {
            append('%').append(HexDigits[code shr 4]).append(HexDigits[code and 0x0F])
        }
    }
}

/**
 * Which of the account's addons a resolution request has the server ask.
 * [Global]: only the addons for everyone (`ownAddons=device`), because the app
 * asks the account's own addons itself, from this device; only a server whose
 * capabilities name `ownAddonsOnDevice` honours it.
 */
enum class ServerAddons {
    All,
    Global,
    ;

    internal fun query(): Map<String, String> = if (this == Global) mapOf("ownAddons" to "device") else emptyMap()
}
