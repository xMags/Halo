package com.lastprojects.halo.sync

import io.ktor.client.HttpClient
import io.ktor.client.engine.mock.MockEngine
import io.ktor.client.engine.mock.respond
import io.ktor.client.request.HttpRequestData
import io.ktor.http.ContentType
import io.ktor.http.HttpHeaders
import io.ktor.http.HttpStatusCode
import io.ktor.http.content.TextContent
import io.ktor.http.headersOf
import com.lastprojects.halo.api.HaloClient
import com.lastprojects.halo.auth.EpochClock
import com.lastprojects.halo.auth.TokenProvider
import com.lastprojects.halo.storage.KeyValueStore
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock

internal class FakeStore : KeyValueStore {
    val values = mutableMapOf<String, String>()

    override fun read(key: String): String? = values[key]

    override fun write(key: String, value: String) {
        values[key] = value
    }

    override fun delete(key: String) {
        values.remove(key)
    }
}

internal class FakeClock(var now: Long = 1_700_000_000_000) : EpochClock {
    override fun nowMs(): Long = now
}

private object StaticTokens : TokenProvider {
    override suspend fun accessToken(): String = "token"

    override suspend fun refreshAccessToken(): String = "token"
}

/**
 * A real client over a mock transport, so tests can assert what actually goes
 * on the wire — which row was sent, and whether a whole document came with it.
 */
internal class RecordingApi(private val reply: (HttpRequestData) -> String) {
    val requests = mutableListOf<HttpRequestData>()

    // Requests come in at once, each on a thread of its own, and [reply] may keep state too.
    private val lock = Mutex()

    val client: HaloClient = HaloClient(
        baseUrl = "https://halo.test",
        tokens = StaticTokens,
        httpClient = HttpClient(
            MockEngine { request ->
                val body = lock.withLock {
                    requests += request
                    reply(request)
                }
                respond(
                    content = body,
                    status = HttpStatusCode.OK,
                    headers = headersOf(HttpHeaders.ContentType, ContentType.Application.Json.toString()),
                )
            },
        ),
    )

    val writes: List<HttpRequestData>
        get() = requests.filter { it.body is TextContent }

    fun bodyOf(index: Int): String = (writes[index].body as TextContent).text
}

/**
 * Models the server closely enough for cache assertions: reads answer with
 * [initial], and a write answers with the rows it was sent — the endpoints
 * return the caller's full merged collection, so echoing the request is what a
 * server holding only those rows would say.
 */
internal fun echoingApi(initial: String = "[]") = RecordingApi { request ->
    (request.body as? TextContent)?.text ?: initial
}
