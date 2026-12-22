package com.lastprojects.halo.screens

import com.lastprojects.halo.api.AddonSource
import com.lastprojects.halo.api.AddonStreams
import com.lastprojects.halo.api.PlayMeter
import com.lastprojects.halo.api.PlaybackNotice
import com.lastprojects.halo.api.Stream
import com.lastprojects.halo.api.StreamsResult
import com.lastprojects.halo.browse.allowanceRefreshDelayMs
import com.lastprojects.halo.cache.QueryState
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertIs
import kotlin.test.assertNull
import kotlin.test.assertTrue

private val Used = PlaybackNotice("plays", "No plays left today", "", "Back at midnight")
private val Meter = PlayMeter("0 plays left today")
private val OwnAddon = AddonStreams(AddonSource("own", "Own"), listOf(Stream(url = "https://cdn.example/a.mkv")))

class PlayAllowanceTest {
    @Test
    fun nothingToBrowseIsBlockedAndSaysWhy() {
        val held = StreamsResult(notice = Used)

        assertTrue(playAllowanceOf(Meter, null, held).blocked)
        assertEquals(Used, playAllowanceOf(Meter, null, held).notice)
        assertIs<StreamsContentState.HeldBack>(streamsContentState(QueryState(value = held)))
    }

    @Test
    fun anOwnAddonsSourceStillPlays() {
        val held = StreamsResult(results = listOf(OwnAddon), notice = Used)

        assertFalse(playAllowanceOf(Meter, null, held).blocked)
        assertIs<StreamsContentState.Sources>(streamsContentState(QueryState(value = held)))
    }

    @Test
    fun sourcesAlreadyFoundStayUntilTheyAreAskedForAgain() {
        val allowance = playAllowanceOf(Meter, Used, StreamsResult(results = listOf(OwnAddon)))

        assertNull(allowance.notice)
        assertFalse(allowance.blocked)
    }

    @Test
    fun theCounterIsAskedForSoonAfterItChangesAndNeverInALoop() {
        assertEquals(302_000L, allowanceRefreshDelayMs(refreshAtMs = 300_000L, nowMs = 0L))
        assertEquals(60_000L, allowanceRefreshDelayMs(refreshAtMs = 0L, nowMs = 900_000L))
        assertEquals(21_600_000L, allowanceRefreshDelayMs(refreshAtMs = 900_000_000L, nowMs = 0L))
    }
}
