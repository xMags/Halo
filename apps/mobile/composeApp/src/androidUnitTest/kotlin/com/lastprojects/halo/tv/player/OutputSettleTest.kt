package com.lastprojects.halo.tv.player

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertTrue
import com.lastprojects.halo.player.frameRateOfDuration

class OutputSettleTest {
    @Test
    fun nothingStartsBeforeTheModeShows() {
        val settle = OutputSettle(dropWindowMs = 3_500, steadyMs = 750)
        assertFalse(settle.step(0, modeShown = false, outputReady = true))
        assertFalse(settle.step(10_000, modeShown = false, outputReady = true))
    }

    @Test
    fun anOutputThatDropsIsAwaitedUntilItIsBackAndSteady() {
        // As on a Fire TV Cube: the mode shows at once, the output drops two seconds later.
        val settle = OutputSettle(dropWindowMs = 3_500, steadyMs = 750)
        assertFalse(settle.step(0, modeShown = true, outputReady = true))
        assertFalse(settle.step(2_200, modeShown = true, outputReady = false))
        assertFalse(settle.step(3_600, modeShown = true, outputReady = true))
        // Back only for a moment, then gone again: the steady time starts over.
        assertFalse(settle.step(3_800, modeShown = true, outputReady = false))
        assertFalse(settle.step(4_000, modeShown = true, outputReady = true))
        assertFalse(settle.step(4_600, modeShown = true, outputReady = true))
        assertTrue(settle.step(4_800, modeShown = true, outputReady = true))
    }

    @Test
    fun anOutputThatStaysStartsOnceTheWindowForADropHasPassed() {
        val settle = OutputSettle(dropWindowMs = 3_500, steadyMs = 750)
        assertFalse(settle.step(1_000, modeShown = true, outputReady = true))
        assertFalse(settle.step(4_000, modeShown = true, outputReady = true))
        assertTrue(settle.step(4_500, modeShown = true, outputReady = true))
    }

    @Test
    fun aStatedFrameDurationGivesTheStandardRate() {
        assertEquals(24_000.0 / 1_001, frameRateOfDuration(41_708_333))
        assertEquals(24.0, frameRateOfDuration(41_666_667))
        assertEquals(25.0, frameRateOfDuration(40_000_000))
        assertEquals(null, frameRateOfDuration(0))
        // Nothing standard is this slow.
        assertEquals(null, frameRateOfDuration(333_333_333))
    }
}
