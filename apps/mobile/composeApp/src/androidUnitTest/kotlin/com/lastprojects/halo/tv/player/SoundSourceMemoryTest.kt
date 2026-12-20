package com.lastprojects.halo.tv.player

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNull
import kotlin.test.assertTrue
import com.lastprojects.halo.storage.RecordingStore

class SoundSourceMemoryTest {
    @Test
    fun aRememberedSourceSurvivesARestartAndIsForgotten() {
        val store = RecordingStore()
        SoundSourceMemory(store).remember("https://cdn.example/a.mkv?token=secret", frameRate = 23.976)
        val again = SoundSourceMemory(store)
        assertTrue(again.contains("https://cdn.example/a.mkv?token=secret"))
        assertEquals(23.976, again.frameRateFor("https://cdn.example/a.mkv?token=secret"))
        assertFalse(again.contains("https://cdn.example/b.mkv"))
        // The URL carries account keys and is never stored.
        assertFalse(store.values.values.any { "secret" in it })

        again.forget("https://cdn.example/a.mkv?token=secret")
        assertFalse(SoundSourceMemory(store).contains("https://cdn.example/a.mkv?token=secret"))
        assertTrue(store.values.isEmpty())
    }

    @Test
    fun aKnownRateIsKeptWhenALaterVisitKnowsNone() {
        val memory = SoundSourceMemory(RecordingStore())
        memory.remember("a", frameRate = 25.0)
        memory.remember("a")
        assertEquals(25.0, memory.frameRateFor("a"))
        memory.remember("b")
        assertTrue(memory.contains("b"))
        assertNull(memory.frameRateFor("b"))
    }

    @Test
    fun onlyTheNewestAreKept() {
        val memory = SoundSourceMemory(RecordingStore(), maxKept = 2)
        memory.remember("a")
        memory.remember("b")
        memory.remember("a")
        memory.remember("c")
        assertTrue(memory.contains("a"))
        assertFalse(memory.contains("b"))
        assertTrue(memory.contains("c"))
    }

    @Test
    fun anythingMalformedIsIgnoredAsAWhole() {
        val one = "0".repeat(64)
        val two = "1".repeat(64)
        assertEquals(emptyMap(), decodeSoundSources(null))
        assertEquals(emptyMap(), decodeSoundSources("v2\n$one"))
        assertEquals(emptyMap(), decodeSoundSources("v1\n$one\nnot-a-digest"))
        assertEquals(emptyMap(), decodeSoundSources("v1\n$one fast"))
        assertEquals(emptyMap(), decodeSoundSources("v1\n$one -24"))
        val stored = linkedMapOf<String, Double?>(one to null, two to 23.976)
        assertEquals(stored, decodeSoundSources(encodeSoundSources(stored)))
    }
}
