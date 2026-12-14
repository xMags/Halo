package com.lastprojects.halo.sync

import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.withTimeoutOrNull
import com.lastprojects.halo.api.HaloBackend
import com.lastprojects.halo.api.WatchState
import com.lastprojects.halo.auth.EpochClock
import com.lastprojects.halo.cache.HaloKey
import com.lastprojects.halo.cache.QueryCache
import com.lastprojects.halo.cache.QueryState
import kotlin.math.floor

/**
 * Playback progress, synced last-write-wins per video.
 *
 * Rows carry a denormalised name and poster so the home screen can render
 * continue-watching entries without joining against the library — a video may
 * be watched without ever being saved.
 */
/** The server's answer about one video's progress, or [Unknown] when it gave none in time. */
sealed interface FreshProgress {
    data class Answered(val state: WatchState?) : FreshProgress

    data object Unknown : FreshProgress
}

class WatchStateRepository(
    private val client: HaloBackend,
    private val cache: QueryCache,
    private val clock: EpochClock,
) {
    /**
     * Reports this run could not send, by video: the server has not seen
     * them, so its answer must not replace them (freshProgressFor). A later
     * report for the same video that goes through clears it.
     */
    private val unsent = MutableStateFlow<Map<String, WatchState>>(emptyMap())

    /**
     * The account's progress, with what this run could not send laid over it:
     * a refetch after a failed report brings the server's older place back,
     * and nothing reading this should show that over the newer one kept here.
     */
    fun observe(): Flow<QueryState<List<WatchState>>> =
        cache.query(HaloKey.WatchStates, HaloKey.WatchStates.staleMs) { client.getWatchStates() }
            .combine(unsent) { state, local ->
                val rows = state.value
                if (rows == null || local.isEmpty()) state else state.copy(value = withUnsent(rows, local.values))
            }

    /** Progress for one video, from whatever is cached or not sent yet. */
    suspend fun progressFor(videoId: String): WatchState? {
        val cached = cache.peek<List<WatchState>>(HaloKey.WatchStates)?.firstOrNull { it.videoId == videoId }
        return listOfNotNull(cached, unsent.value[videoId]).maxByOrNull { it.updatedAt }
    }

    /**
     * What the server says about one video now, asked for up to [waitMillis].
     * An answer is the truth, absence included: the history it returns leaves
     * removals out, so a video missing from it was removed elsewhere. The
     * cached copy can predate progress (or a removal) made on another device,
     * and resuming from it would report that old position as the newest.
     */
    suspend fun freshProgressFor(videoId: String, waitMillis: Long): FreshProgress {
        val rows = withTimeoutOrNull(waitMillis) {
            try {
                client.getWatchStates()
            } catch (cancellation: CancellationException) {
                throw cancellation
            } catch (_: Exception) {
                null
            }
        } ?: return FreshProgress.Unknown
        val server = rows.firstOrNull { it.videoId == videoId }
        // The answer is the truth only about what the server has seen. A
        // cached row newer than its row (progress whose save failed, or one
        // that raced the read) still wins, and so does a report this run
        // could not send, even against an absence.
        val cached = progressFor(videoId)?.takeIf { server != null }
        val local = unsent.value[videoId]
        return FreshProgress.Answered(listOfNotNull(server, cached, local).maxByOrNull { it.updatedAt })
    }

    /**
     * Records a progress sample, or returns null when the sample is not worth
     * recording: anything shorter than [MinDurationSec] is a trailer or a clip
     * rather than something to resume, and the first [MinPositionSec] cover
     * opening the wrong thing and backing out. Writing those would fill the
     * continue-watching row with noise.
     *
     * [name] should be the show's name for an episode rather than the episode
     * title, because the row represents the show in the UI.
     */
    suspend fun report(
        videoId: String,
        itemId: String,
        positionSec: Double,
        durationSec: Double,
        name: String? = null,
        poster: String? = null,
    ): WatchState? {
        if (durationSec < MinDurationSec || positionSec < MinPositionSec) return null
        val state = WatchState(
            videoId = videoId,
            itemId = itemId,
            // Whole seconds are enough to resume, and keep the row stable when
            // the same position is reported twice.
            positionSec = floor(positionSec),
            durationSec = floor(durationSec),
            watched = positionSec / durationSec >= WatchedThreshold,
            name = SyncFields.name(name),
            poster = SyncFields.poster(poster),
            updatedAt = clock.nowMs(),
        )
        try {
            cache.mutate<List<WatchState>>(
                key = HaloKey.WatchStates,
                optimistic = { current -> current.orEmpty().upsert(state) },
                // Per-row merge server-side, so only the changed row is sent.
                put = { client.putWatchStates(listOf(state)) },
            )
        } catch (cancellation: CancellationException) {
            throw cancellation
        } catch (failure: Throwable) {
            unsent.update { it + (videoId to state) }
            throw failure
        }
        unsent.update { it - videoId }
        return state
    }

    /** The cached rows, or null while the history has not loaded: a mark then has nothing to build on. */
    fun cached(): List<WatchState>? = cache.peekNow<List<WatchState>>(HaloKey.WatchStates)

    /** "Mark as watched" for each target, first to last, against the rows as they are now. */
    suspend fun markWatched(targets: List<WatchMarkTarget>, runtimeSec: Double?) {
        if (targets.isEmpty()) return
        val existing = cached().orEmpty().associateBy { it.videoId }
        write(watchedRowsInOrder(targets, existing, runtimeSec, clock.nowMs()))
    }

    suspend fun markUnwatched(target: WatchMarkTarget) {
        val existing = cached()?.firstOrNull { it.videoId == target.videoId }
        write(listOf(unwatchedRow(target, existing, clock.nowMs())))
    }

    /**
     * Removes the rows from the watch history ([removedRows]). Servers leave
     * tombstones out of what they send back, so a removal they understood is
     * gone from the echo; one still there means a server that does not know
     * removals yet, and that is said rather than shown as done.
     */
    suspend fun remove(states: List<WatchState>) {
        if (states.isEmpty()) return
        val rows = removedRows(states, clock.nowMs())
        val removed = rows.mapTo(mutableSetOf()) { it.videoId }
        val echo = write(rows)
        if (echo.any { it.videoId in removed }) throw RemovalUnsupportedException()
    }

    /** Batches, so clearing a long history is not one huge request; the cache keeps the last echo. */
    private suspend fun write(rows: List<WatchState>): List<WatchState> {
        var echo: List<WatchState> = emptyList()
        for (batch in rows.chunked(WriteBatchSize)) {
            echo = cache.mutate<List<WatchState>>(
                key = HaloKey.WatchStates,
                optimistic = { current ->
                    batch.fold(current.orEmpty()) { list, row ->
                        if (row.removedAt != null) list.filterNot { it.videoId == row.videoId } else list.upsert(row)
                    }
                },
                put = { client.putWatchStates(batch) },
            )
            // Sent and newer than any position this run failed to send: an
            // older unsent row must not bring a removed or marked video back.
            val sent = batch.mapTo(HashSet()) { it.videoId }
            unsent.update { it - sent }
        }
        return echo
    }

    private fun List<WatchState>.upsert(state: WatchState): List<WatchState> {
        val index = indexOfFirst { it.videoId == state.videoId }
        if (index < 0) return this + state
        return toMutableList().apply { set(index, state) }
    }

    companion object {
        /**
         * [server] with each of [unsent] that is newer laid over its row, in
         * the server's order; rows only [unsent] has come after.
         */
        internal fun withUnsent(server: List<WatchState>, unsent: Collection<WatchState>): List<WatchState> {
            val rows = server.toMutableList()
            for (state in unsent) {
                val index = rows.indexOfFirst { it.videoId == state.videoId }
                when {
                    index < 0 -> rows += state
                    state.updatedAt > rows[index].updatedAt -> rows[index] = state
                }
            }
            return rows
        }

        /** Past this fraction the video counts as watched rather than in progress. */
        const val WatchedThreshold = 0.9

        const val MinDurationSec = 60.0
        const val MinPositionSec = 5.0

        private const val WriteBatchSize = 500
    }
}

/** The server kept rows it was asked to remove: it predates removals from the watch history. */
class RemovalUnsupportedException :
    IllegalStateException("Your Halo server cannot remove history yet. Nothing was lost; it needs updating first.")
