package com.lastprojects.halo.browse

import kotlinx.coroutines.flow.Flow
import com.lastprojects.halo.api.Allowance
import com.lastprojects.halo.api.HaloClient
import com.lastprojects.halo.cache.HaloKey
import com.lastprojects.halo.cache.QueryCache
import com.lastprojects.halo.cache.QueryState
import com.lastprojects.halo.people.Capabilities

/** What the account may still play, on a server that counts it; nothing to show on any other. */
internal class AllowanceRepository(
    private val client: HaloClient?,
    private val cache: QueryCache,
    private val capabilities: suspend () -> Capabilities,
) {
    /** The counter and, for [videoId], why it cannot play now; the counter alone for null. */
    fun observe(videoId: String?): Flow<QueryState<Allowance>> {
        val key = HaloKey.Allowance(videoId)
        return cache.query(key, key.staleMs) { load(videoId) }
    }

    suspend fun refresh(videoId: String?) = cache.invalidate(HaloKey.Allowance(videoId))

    private suspend fun load(videoId: String?): Allowance {
        if (client == null || !capabilities().playbackRules) return Allowance.None
        return client.getAllowance(videoId)
    }
}

/** How long to wait before asking again about a counter that changes at [refreshAtMs]. */
internal fun allowanceRefreshDelayMs(refreshAtMs: Long, nowMs: Long): Long =
    (refreshAtMs - nowMs + AfterTheChangeMs).coerceIn(ShortestWaitMs, LongestWaitMs)

/** Asked a little after the change is due, so the server has made it. */
private const val AfterTheChangeMs = 2_000L

/** A time already past (a clock that runs ahead) must not ask in a loop. */
private const val ShortestWaitMs = 60_000L

/** Asked again at least this often, which also catches a clock set meanwhile. */
private const val LongestWaitMs = 6 * 60 * 60 * 1_000L
