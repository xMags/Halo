package com.lastprojects.halo.sync

import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.withContext
import kotlinx.coroutines.test.runTest
import com.lastprojects.halo.api.WatchState
import com.lastprojects.halo.cache.QueryCache
import kotlin.test.Test
import kotlin.test.assertContains
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

class WatchStateRepositoryTest {
    private fun repository(
        api: RecordingApi,
        clock: FakeClock,
        cache: QueryCache,
    ) = WatchStateRepository(api.client, cache, clock)

    @Test
    fun recordsProgressForAVideo() = runTest {
        val api = RecordingApi { """[]""" }
        val clock = FakeClock()
        val repo = repository(api, clock, QueryCache(backgroundScope, clock))

        val state = repo.report(
            videoId = "tt0944947:1:2",
            itemId = "series:tt0944947",
            positionSec = 725.4,
            durationSec = 3180.9,
            name = "Game of Thrones",
            poster = "https://images.example/got.jpg",
        )

        assertNotNull(state)
        assertEquals("tt0944947:1:2", state.videoId)
        // Whole seconds: sub-second precision cannot change where playback
        // resumes, and keeps repeated reports from churning the row.
        assertEquals(725.0, state.positionSec)
        assertEquals(3180.0, state.durationSec)
        assertEquals(false, state.watched)
        assertEquals(clock.now, state.updatedAt)
    }

    @Test
    fun resumeReadsAgainSoProgressFromAnotherDeviceWins() = runTest {
        var reply = """[{"videoId":"v","itemId":"i","positionSec":100.0,"durationSec":3600.0,"watched":false,"updatedAt":10}]"""
        val api = RecordingApi { reply }
        val clock = FakeClock()
        val repo = repository(api, clock, QueryCache(backgroundScope, clock))
        repo.observe().first { it.value != null }

        // Another device watched further since the history was cached.
        reply = """[{"videoId":"v","itemId":"i","positionSec":900.0,"durationSec":3600.0,"watched":false,"updatedAt":20}]"""

        val answer = onRealTime { repo.freshProgressFor("v", waitMillis = 5_000) }
        assertEquals(900.0, (answer as FreshProgress.Answered).state?.positionSec)
    }

    @Test
    fun aServerThatFailsGivesNoAnswerSoTheCachedPlaceStands() = runTest {
        var fail = false
        val api = RecordingApi {
            if (fail) error("offline")
            """[{"videoId":"v","itemId":"i","positionSec":100.0,"durationSec":3600.0,"watched":false,"updatedAt":10}]"""
        }
        val clock = FakeClock()
        val repo = repository(api, clock, QueryCache(backgroundScope, clock))
        repo.observe().first { it.value != null }
        fail = true

        assertEquals(FreshProgress.Unknown, onRealTime { repo.freshProgressFor("v", waitMillis = 5_000) })
    }

    @Test
    fun progressTheServerHasNotSeenOutlastsItsAnswer() = runTest {
        var offline = false
        var server = """[{"videoId":"v","itemId":"i","positionSec":100.0,"durationSec":3600.0,"watched":false,"updatedAt":10}]"""
        val api = RecordingApi { request ->
            if (offline) error("offline")
            if (request.method == io.ktor.http.HttpMethod.Put) "[]" else server
        }
        val clock = FakeClock()
        val repo = repository(api, clock, QueryCache(backgroundScope, clock))
        repo.observe().first { it.value != null }

        // Watched further offline: the report cannot be sent.
        offline = true
        assertFailsWith<IllegalStateException> { repo.report("v", "i", positionSec = 900.0, durationSec = 3600.0) }
        offline = false

        val answer = onRealTime { repo.freshProgressFor("v", waitMillis = 5_000) } as FreshProgress.Answered
        assertEquals(900.0, answer.state?.positionSec)

        // Even when the server no longer has the video at all.
        server = "[]"
        val absent = onRealTime { repo.freshProgressFor("v", waitMillis = 5_000) } as FreshProgress.Answered
        assertEquals(900.0, absent.state?.positionSec)
    }

    @Test
    fun progressNotSentYetShowsOverTheServersOlderCopy() = runTest {
        var offline = false
        val server = """[{"videoId":"v","itemId":"i","positionSec":100.0,"durationSec":3600.0,"watched":false,"updatedAt":10}]"""
        val api = RecordingApi { request ->
            if (offline) error("offline")
            if (request.method == io.ktor.http.HttpMethod.Put) "[]" else server
        }
        val clock = FakeClock()
        val repo = repository(api, clock, QueryCache(backgroundScope, clock))
        repo.observe().first { it.value != null }
        offline = true
        assertFailsWith<IllegalStateException> { repo.report("v", "i", positionSec = 900.0, durationSec = 3600.0) }
        offline = false

        // The failed report made the history stale: reading it again fetches
        // the server's copy, which still has the older place.
        val shown = onRealTime { repo.observe().first { it.value != null && !it.isFetching && it.error == null } }
        assertEquals(listOf(900.0), shown.value?.map { it.positionSec })
        assertEquals(900.0, repo.progressFor("v")?.positionSec)
    }

    @Test
    fun unsentRowsReplaceOnlyOlderRowsAndJoinAtTheEnd() {
        fun row(id: String, at: Long) = WatchState(videoId = id, itemId = "i", positionSec = at.toDouble(), durationSec = 3600.0, watched = false, updatedAt = at)
        val merged = WatchStateRepository.withUnsent(
            server = listOf(row("a", 10), row("b", 50)),
            unsent = listOf(row("b", 20), row("a", 30), row("c", 5)),
        )
        assertEquals(listOf("a" to 30L, "b" to 50L, "c" to 5L), merged.map { it.videoId to it.updatedAt })
    }

    @Test
    fun aRemovalThatGoesThroughForgetsAnOlderUnsentPosition() = runTest {
        var offline = false
        val api = RecordingApi { request ->
            if (offline) error("offline")
            if (request.method == io.ktor.http.HttpMethod.Put) "[]" else "[]"
        }
        val clock = FakeClock()
        val repo = repository(api, clock, QueryCache(backgroundScope, clock))
        repo.observe().first { it.value != null }
        offline = true
        assertFailsWith<IllegalStateException> { repo.report("v", "i", positionSec = 900.0, durationSec = 3600.0) }
        offline = false

        repo.remove(listOf(WatchState(videoId = "v", itemId = "i", positionSec = 900.0, durationSec = 3600.0, watched = false, updatedAt = 1)))

        assertEquals(FreshProgress.Answered(null), onRealTime { repo.freshProgressFor("v", waitMillis = 5_000) })
    }

    @Test
    fun aVideoMissingFromAFreshReadWasRemovedElsewhere() = runTest {
        val api = RecordingApi { """[]""" }
        val clock = FakeClock()
        val repo = repository(api, clock, QueryCache(backgroundScope, clock))

        assertEquals(FreshProgress.Answered(null), onRealTime { repo.freshProgressFor("v", waitMillis = 5_000) })
    }

    @Test
    fun ignoresClipsTooShortToResume() = runTest {
        val api = RecordingApi { """[]""" }
        val clock = FakeClock()
        val repo = repository(api, clock, QueryCache(backgroundScope, clock))

        val state = repo.report("v", "i", positionSec = 30.0, durationSec = 45.0)

        assertNull(state)
        assertEquals(0, api.writes.size)
    }

    @Test
    fun ignoresTheFirstFewSecondsOfPlayback() = runTest {
        // Opening the wrong episode and backing out should not put it in the
        // continue-watching row.
        val api = RecordingApi { """[]""" }
        val clock = FakeClock()
        val repo = repository(api, clock, QueryCache(backgroundScope, clock))

        assertNull(repo.report("v", "i", positionSec = 3.0, durationSec = 3600.0))
        assertEquals(0, api.writes.size)
    }

    @Test
    fun marksAVideoWatchedNearTheEnd() = runTest {
        val api = RecordingApi { """[]""" }
        val clock = FakeClock()
        val cache = QueryCache(backgroundScope, clock)
        val repo = repository(api, clock, cache)

        val justBefore = repo.report("v1", "i", positionSec = 890.0, durationSec = 1000.0)
        val atThreshold = repo.report("v2", "i", positionSec = 900.0, durationSec = 1000.0)

        assertEquals(false, justBefore?.watched)
        assertEquals(true, atThreshold?.watched)
    }

    @Test
    fun dropsDisplayFieldsTheServerWouldReject() = runTest {
        val api = RecordingApi { """[]""" }
        val clock = FakeClock()
        val repo = repository(api, clock, QueryCache(backgroundScope, clock))

        val state = repo.report(
            videoId = "v",
            itemId = "i",
            positionSec = 100.0,
            durationSec = 1000.0,
            name = "  ",
            poster = "poster.jpg",
        )

        assertNotNull(state)
        assertNull(state.name)
        assertNull(state.poster)
        val body = api.bodyOf(0)
        assertTrue("poster" !in body && "\"name\"" !in body, "rejected fields must be omitted: $body")
    }

    @Test
    fun aRemovalSendsATombstoneAndLeavesTheCacheWithoutTheRow() = runTest {
        val row = """{"videoId":"v","itemId":"movie:v","positionSec":90.0,"durationSec":1000.0,"watched":false,"updatedAt":1}"""
        var removed = false
        val api = RecordingApi { if (removed) "[]" else "[$row]" }
        val clock = FakeClock()
        val repo = repository(api, clock, QueryCache(backgroundScope, clock))
        val loaded = repo.observe().first { it.value?.isNotEmpty() == true }.value.orEmpty()

        removed = true
        repo.remove(loaded)

        assertContains(api.bodyOf(0), "\"removedAt\":${clock.now}")
        assertEquals(emptyList(), repo.cached())
    }

    @Test
    fun aServerThatKeepsARemovedRowIsReportedRatherThanShownAsDone() = runTest {
        val row = """{"videoId":"v","itemId":"movie:v","positionSec":90.0,"durationSec":1000.0,"watched":false,"updatedAt":1}"""
        val api = RecordingApi { "[$row]" }
        val clock = FakeClock()
        val repo = repository(api, clock, QueryCache(backgroundScope, clock))
        val loaded = repo.observe().first { it.value?.isNotEmpty() == true }.value.orEmpty()

        assertFailsWith<RemovalUnsupportedException> { repo.remove(loaded) }
    }

    @Test
    fun sendsOnlyTheChangedRow() = runTest {
        val stored = """[{"videoId":"other","itemId":"i","positionSec":10.0,"durationSec":100.0,
            "watched":false,"updatedAt":1}]""".trimIndent()
        val api = RecordingApi { stored }
        val clock = FakeClock()
        val cache = QueryCache(backgroundScope, clock)
        val repo = repository(api, clock, cache)
        repo.observe().first { it.value?.isNotEmpty() == true }

        repo.report("v", "i", positionSec = 100.0, durationSec = 1000.0)

        val body = api.bodyOf(0)
        assertContains(body, "\"videoId\":\"v\"")
        assertTrue("other" !in body, "an unrelated row must not be echoed back with our timestamp: $body")
    }

    @Test
    fun replacesTheEarlierSampleForTheSameVideo() = runTest {
        val api = echoingApi()
        val clock = FakeClock()
        val cache = QueryCache(backgroundScope, clock)
        val repo = repository(api, clock, cache)

        repo.report("v", "i", positionSec = 100.0, durationSec = 1000.0)
        clock.now += 15_000
        repo.report("v", "i", positionSec = 200.0, durationSec = 1000.0)

        assertEquals(200.0, repo.progressFor("v")?.positionSec)
    }
}

/** The resume read's timeout runs on the clock, and the mock server answers on real threads. */
private suspend fun <T> onRealTime(block: suspend () -> T): T = withContext(Dispatchers.Default) { block() }
