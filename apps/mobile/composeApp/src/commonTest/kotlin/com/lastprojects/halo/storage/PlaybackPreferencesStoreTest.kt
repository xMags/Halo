package com.lastprojects.halo.storage

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertTrue

class PlaybackPreferencesStoreTest {
    @Test
    fun resumingAndTheBadgeAreOnAndTheStepIsTenUntilChosen() {
        val store = PlaybackPreferencesStore(RecordingStore())

        assertTrue(store.resumePlayback.value)
        assertTrue(store.qualityBadge.value)
        assertEquals(10, store.seekStepSeconds.value)
    }

    @Test
    fun choicesAreKeptAndReadBack() {
        val backing = RecordingStore()
        PlaybackPreferencesStore(backing).apply {
            setResumePlayback(false)
            setQualityBadge(false)
            setSeekStepSeconds(30)
        }

        val reopened = PlaybackPreferencesStore(backing)
        assertFalse(reopened.resumePlayback.value)
        assertFalse(reopened.qualityBadge.value)
        assertEquals(30, reopened.seekStepSeconds.value)
    }

    @Test
    fun aStepThatIsNotOneOfTheChoicesIsNeverHeld() {
        val store = PlaybackPreferencesStore(RecordingStore(mapOf(StorageKeys.SeekStep to "7")))
        assertEquals(10, store.seekStepSeconds.value)

        store.setSeekStepSeconds(45)
        assertEquals(10, store.seekStepSeconds.value)
        assertEquals(10, seekStepOf("junk"))
    }
}
