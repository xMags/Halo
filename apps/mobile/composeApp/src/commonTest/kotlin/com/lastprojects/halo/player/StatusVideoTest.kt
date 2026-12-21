package com.lastprojects.halo.player

import com.lastprojects.halo.api.HaloJson
import com.lastprojects.halo.vectors.RuleVectors
import io.ktor.client.HttpClient
import io.ktor.client.engine.mock.MockEngine
import io.ktor.client.engine.mock.respond
import io.ktor.client.request.HttpRequestData
import io.ktor.http.HttpHeaders
import io.ktor.http.HttpStatusCode
import io.ktor.http.headersOf
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull
import kotlin.test.assertTrue
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.awaitCancellation
import kotlinx.coroutines.test.runTest
import kotlinx.coroutines.withContext
import kotlinx.serialization.json.JsonNull
import kotlinx.serialization.json.boolean
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.long

/** The shared status-video vectors, and the probe's own cases from `statusVideo.test.ts`. */
class StatusVideoTest {
    /**
     * On a real dispatcher: the mock engine answers on its own thread, and
     * under the test's virtual clock the probe's timeout would fire first.
     */
    private suspend fun StatusVideoProbe.ask(url: String, headers: Map<String, String> = emptyMap(), bySize: Boolean = true, timeoutMillis: Long = StatusProbeTimeoutMillis) =
        withContext(Dispatchers.Default) { kindOf(url, headers, bySize, timeoutMillis = timeoutMillis) }

    @Test
    fun anAnswerIsAStatusClipOrTheTitleByWhereTheLinkEndedUp() {
        val answers = HaloJson.parseToJsonElement(RuleVectors.statusVideo).jsonObject.getValue("answers").jsonArray
        assertTrue(answers.isNotEmpty())
        for (case in answers.map { it.jsonObject }) {
            val name = case.getValue("name").jsonPrimitive.content
            val answer = PlaybackAnswer(
                url = case.getValue("url").jsonPrimitive.content,
                contentType = case["contentType"]?.takeIf { it != JsonNull }?.jsonPrimitive?.content,
                totalBytes = case["totalBytes"]?.takeIf { it != JsonNull }?.jsonPrimitive?.long,
            )
            val expected = case["kind"]?.takeIf { it != JsonNull }?.jsonPrimitive?.content
            val actual = statusVideoKind(
                answer,
                bySize = case.getValue("bySize").jsonPrimitive.boolean,
                declaredBytes = case["videoSize"]?.takeIf { it != JsonNull }?.jsonPrimitive?.long,
            )
            assertEquals(expected, actual?.name?.lowercase(), name)
        }
    }

    @Test
    fun theProbeAsksForOneByteAndReadsWhereTheLinkEndedUp() = runTest {
        val seen = mutableListOf<HttpRequestData>()
        val probe = StatusVideoProbe(
            HttpClient(
                MockEngine { request ->
                    seen += request
                    if (request.url.host == "halo.example") {
                        respond("", HttpStatusCode.Found, headersOf(HttpHeaders.Location, "https://acmestreams.example/videos/downloading_v3.mp4"))
                    } else {
                        respond(
                            "x",
                            HttpStatusCode.PartialContent,
                            headersOf(HttpHeaders.ContentType to listOf("video/mp4"), HttpHeaders.ContentRange to listOf("bytes 0-0/118743")),
                        )
                    }
                },
            ),
        )

        val kind = probe.ask("https://halo.example/play/t", mapOf("Referer" to "https://addon.example/"))

        assertEquals(StatusVideoKind.Downloading, kind)
        assertEquals("bytes=0-0", seen.first().headers[HttpHeaders.Range])
        assertEquals("https://addon.example/", seen.first().headers["Referer"])
    }

    @Test
    fun theSizeComesFromContentRangeNeverARangedContentLength() = runTest {
        val big = StatusVideoProbe(
            HttpClient(
                MockEngine {
                    respond(
                        "x",
                        HttpStatusCode.PartialContent,
                        headersOf(
                            HttpHeaders.ContentType to listOf("video/mp4"),
                            HttpHeaders.ContentRange to listOf("bytes 0-0/3000000000"),
                        ),
                    )
                },
            ),
        )
        assertNull(big.ask("https://a.example/p"))

        val whole = StatusVideoProbe(
            HttpClient(
                MockEngine {
                    respond(
                        "x",
                        HttpStatusCode.OK,
                        headersOf(HttpHeaders.ContentType to listOf("video/mp4"), HttpHeaders.ContentLength to listOf("500000")),
                    )
                },
            ),
        )
        assertEquals(StatusVideoKind.Unknown, whole.ask("https://a.example/p"))
        // A pasted link may really be a short clip.
        assertNull(whole.ask("https://a.example/p", bySize = false))
    }

    @Test
    fun theProbeFailsOpen() = runTest {
        val offline = StatusVideoProbe(HttpClient(MockEngine { throw IllegalStateException("offline") }))
        assertNull(offline.ask("https://a.example/p"))

        val refused = StatusVideoProbe(HttpClient(MockEngine { respond("no", HttpStatusCode.BadGateway) }))
        assertNull(refused.ask("https://slate.elfhosted.com/x"))

        val hanging = StatusVideoProbe(HttpClient(MockEngine { awaitCancellation() }))
        assertNull(hanging.ask("https://a.example/p", timeoutMillis = 20))
    }

    @Test
    fun eachKindSaysWhatTheDesktopSays() {
        assertEquals("Not ready yet", statusVideoCopy(StatusVideoKind.Downloading).title)
        assertEquals("This source didn't work", statusVideoCopy(StatusVideoKind.Failed).title)
    }
}
