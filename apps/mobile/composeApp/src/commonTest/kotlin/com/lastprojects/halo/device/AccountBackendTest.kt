package com.lastprojects.halo.device

import io.ktor.client.HttpClient
import io.ktor.client.engine.mock.MockEngine
import io.ktor.client.engine.mock.respond
import io.ktor.client.request.HttpRequestData
import io.ktor.client.statement.bodyAsText
import io.ktor.http.ContentType
import io.ktor.http.HttpHeaders
import io.ktor.http.HttpMethod
import io.ktor.http.HttpStatusCode
import io.ktor.http.headersOf
import com.lastprojects.halo.api.HaloClient
import com.lastprojects.halo.auth.EpochClock
import com.lastprojects.halo.auth.TokenProvider
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull
import kotlin.test.assertTrue

private const val Server = "https://halo.example"

private object Tokens : TokenProvider {
    override suspend fun accessToken(): String = "access"
    override suspend fun refreshAccessToken(): String = "access"
}

private fun manifest(id: String) =
    """{"id":"$id","version":"1.0.0","name":"$id","resources":["stream","meta","subtitles","catalog"],""" +
        """"types":["movie","series"],"catalogs":[{"type":"movie","id":"top"}],"idPrefixes":["tt","own:"]}"""

private val AddonList = """{"global":[{"id":"g1","manifest":${manifest("global")},"position":0}],""" +
    """"user":[{"id":"own1","transportUrl":"https://own.test/manifest.json","manifest":${manifest("own")},"position":0},""" +
    """{"id":"copy1","transportUrl":"https://copy.test/manifest.json","providedGlobally":true,""" +
    """"manifest":${manifest("copy")},"position":1}]}"""

/** A server and the account's addons, answering by URL; every request is recorded. */
private class Rig(serverSplits: Boolean = true, disabled: Set<String> = emptySet()) {
    val asked = mutableListOf<HttpRequestData>()

    // The server and the addons are asked at once, each on a thread of its own.
    private val askedLock = Mutex()
    val routes = mutableMapOf<String, Pair<Int, String>>()
    var addons = AddonList

    init {
        val capabilities = if (serverSplits) """{"people":false,"ownAddonsOnDevice":true}""" else """{"people":false}"""
        routes["$Server/capabilities"] = 200 to capabilities
    }

    private val engine = MockEngine { request ->
        askedLock.withLock { asked += request }
        val url = request.url.toString()
        val (status, body) = when {
            url == "$Server/addons" && request.method == HttpMethod.Get -> 200 to addons
            url == "$Server/addons" -> 200 to "[]"
            else -> routes[url] ?: (404 to """{"error":"not found"}""")
        }
        respond(body, HttpStatusCode.fromValue(status), headersOf(HttpHeaders.ContentType, ContentType.Application.Json.toString()))
    }
    private val http = HttpClient(engine)
    val backend = AccountBackend(HaloClient(Server, Tokens, http) {}, http, EpochClock { 0L }, disabledAddons = { disabled })

    fun askedTo(prefix: String) = asked.count { it.url.toString().startsWith(prefix) }
}

class AccountBackendTest {
    @Test
    fun ownAddonsStillAnswerWhenThePlanHoldsTheServersBack() = realTimeTest {
        val rig = Rig()
        rig.routes["$Server/streams?type=movie&videoId=tt1&ownAddons=device"] =
            403 to """{"error":"Your plan has no plays left","notice":{"kind":"plays","title":"No plays left today"}}"""
        rig.routes["https://own.test/stream/movie/tt1.json"] = 200 to """{"streams":[{"url":"https://cdn.test/o.mkv"}]}"""

        val answer = rig.backend.getStreams("movie", "tt1")

        assertEquals(listOf("own1"), answer.results.map { it.addon.id })
        assertEquals("No plays left today", answer.notice?.title)
    }

    @Test
    fun anOwnAddonTheViewerTurnedOffIsNotAskedHere() = realTimeTest {
        val rig = Rig(disabled = setOf("own1"))
        rig.routes["$Server/streams?type=movie&videoId=tt1&ownAddons=device"] =
            200 to """{"results":[{"addon":{"id":"g1","name":"global"},"streams":[{"url":"https://cdn.test/g.mkv"}]}],"errors":[]}"""
        rig.routes["https://own.test/stream/movie/tt1.json"] = 200 to """{"streams":[{"url":"https://cdn.test/o.mkv"}]}"""

        val answer = rig.backend.getStreams("movie", "tt1")

        assertEquals(listOf("g1"), answer.results.map { it.addon.id })
        assertEquals(0, rig.askedTo("https://own.test/"))
    }

    @Test
    fun ownStreamsAreAskedHereBesideTheServers() = realTimeTest {
        val rig = Rig()
        rig.routes["$Server/streams?type=movie&videoId=tt1&ownAddons=device"] =
            200 to """{"results":[{"addon":{"id":"g1","name":"global"},"streams":[{"url":"https://cdn.test/g.mkv"}]}],"errors":[]}"""
        rig.routes["https://own.test/stream/movie/tt1.json"] = 200 to """{"streams":[{"url":"https://cdn.test/o.mkv"}]}"""

        val answer = rig.backend.getStreams("movie", "tt1")

        assertEquals(listOf("g1", "own1"), answer.results.map { it.addon.id })
        // Left unranked, so the sources page ranks every addon's streams together.
        assertNull(answer.rankedFor)
        assertEquals(1, rig.askedTo("https://own.test/stream/"))
        assertEquals(0, rig.askedTo("https://copy.test/"))
    }

    @Test
    fun aServerThatCannotSplitIsAskedForEverything() = realTimeTest {
        val rig = Rig(serverSplits = false)
        rig.routes["$Server/streams?type=movie&videoId=tt1"] = 200 to """{"results":[],"errors":[]}"""

        rig.backend.getStreams("movie", "tt1")

        assertEquals(0, rig.askedTo("https://own.test/"))
        assertEquals(0, rig.asked.count { it.url.parameters["ownAddons"] != null })
    }

    @Test
    fun theServersTitlePageWinsAndOwnAddonsFillTheGap() = realTimeTest {
        val rig = Rig()
        rig.routes["$Server/meta?type=movie&id=tt1&ownAddons=device"] =
            200 to """{"meta":{"id":"tt1","type":"movie","name":"Global"}}"""
        rig.routes["https://own.test/meta/movie/tt1.json"] = 200 to """{"meta":{"id":"tt1","type":"movie","name":"Own"}}"""
        rig.routes["$Server/meta?type=movie&id=own%3A2&ownAddons=device"] = 404 to """{"error":"no metadata found"}"""
        rig.routes["https://own.test/meta/movie/own%3A2.json"] = 200 to """{"meta":{"id":"own:2","type":"movie","name":"Own 2"}}"""

        assertEquals("Global", rig.backend.getMeta("movie", "tt1").meta.name)
        assertEquals("Own 2", rig.backend.getMeta("movie", "own:2").meta.name)
    }

    @Test
    fun theNextStreamComesFromTheOwnAddonThatServedThisOne() = realTimeTest {
        val rig = Rig()
        // Asked without the addon and its group: the server may not ask it.
        rig.routes["$Server/next-episode?type=series&metaId=tt9&videoId=tt9%3A1%3A1&ownAddons=device"] =
            200 to """{"video":{"id":"tt9:1:2","season":1,"episode":2},"stream":null}"""
        rig.routes["https://own.test/stream/series/tt9%3A1%3A2.json"] = 200 to
            """{"streams":[{"url":"https://cdn.test/other.mkv","behaviorHints":{"bingeGroup":"other"}},""" +
            """{"url":"https://cdn.test/next.mkv","behaviorHints":{"bingeGroup":"same"}}]}"""

        val next = rig.backend.getNextEpisode("series", "tt9", "tt9:1:1", addonId = "own1", bingeGroup = "same")

        assertEquals("tt9:1:2", next.video?.id)
        assertEquals("https://cdn.test/next.mkv", next.stream?.url)
    }

    @Test
    fun anOwnCatalogIsAskedHere() = realTimeTest {
        val rig = Rig()
        rig.routes["https://own.test/catalog/movie/top.json"] =
            200 to """{"metas":[{"id":"tt1","type":"movie","name":"Film"}]}"""

        val catalog = rig.backend.getCatalog("own1", "movie", "top")

        assertEquals(1, catalog.metas.size)
        assertEquals(0, rig.askedTo("$Server/catalog"))
    }

    @Test
    fun anOwnAddonsSubtitleFileIsFetchedFromItsHost() = realTimeTest {
        val rig = Rig()
        rig.routes["$Server/subtitles?type=movie&videoId=tt1&ownAddons=device"] = 200 to
            """{"results":[{"addon":{"id":"g1","name":"global"},"subtitles":[{"id":"g","url":"https://subs.test/g.srt","lang":"eng"}]}],"errors":[],"hashMatched":false}"""
        rig.routes["https://own.test/subtitles/movie/tt1.json"] =
            200 to """{"subtitles":[{"id":"o","url":"https://subs.test/o.srt","lang":"eng"}]}"""
        rig.routes["https://subs.test/o.srt"] = 200 to "own file"
        rig.routes["$Server/addon-proxy?url=https%3A%2F%2Fsubs.test%2Fg.srt"] = 200 to "proxied file"

        val subtitles = rig.backend.getSubtitles("movie", "tt1")
        assertEquals(listOf("g1", "own1"), subtitles.results.map { it.addon.id })

        assertEquals("own file", rig.backend.openSubtitleFile("https://subs.test/o.srt").bodyAsText())
        assertEquals("proxied file", rig.backend.openSubtitleFile("https://subs.test/g.srt").bodyAsText())
    }

    @Test
    fun aSavedListIsLearntAgain() = realTimeTest {
        val rig = Rig()
        rig.routes["$Server/streams?type=movie&videoId=tt1&ownAddons=device"] = 200 to """{"results":[],"errors":[]}"""
        rig.routes["https://own.test/stream/movie/tt1.json"] = 200 to """{"streams":[{"url":"https://cdn.test/o.mkv"}]}"""
        rig.backend.getStreams("movie", "tt1")
        rig.backend.getStreams("movie", "tt1")
        assertEquals(1, rig.asked.count { it.url.toString() == "$Server/addons" && it.method == HttpMethod.Get })
        assertEquals(2, rig.askedTo("https://own.test/"))

        rig.addons = """{"global":[],"user":[]}"""
        rig.backend.putAddons(emptyList())
        rig.backend.getStreams("movie", "tt1")

        // The list is asked for again, and the addon that left is not asked.
        assertEquals(2, rig.asked.count { it.url.toString() == "$Server/addons" && it.method == HttpMethod.Get })
        assertEquals(2, rig.askedTo("https://own.test/"))
        assertTrue(rig.asked.any { it.method == HttpMethod.Put })
    }
}
