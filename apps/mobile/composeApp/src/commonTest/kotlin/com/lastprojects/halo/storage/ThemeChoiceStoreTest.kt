package com.lastprojects.halo.storage

import com.lastprojects.halo.ui.HaloScheme
import kotlin.test.Test
import kotlin.test.assertEquals

class ThemeChoiceStoreTest {
    @Test
    fun aFreshInstallFollowsTheDevice() {
        assertEquals(ThemeChoice.System, ThemeChoiceStore(RecordingStore()).choice.value)
    }

    @Test
    fun aStoredChoiceIsRestoredAndAnUnknownOneReadsAsSystem() {
        assertEquals(
            ThemeChoice.Light,
            ThemeChoiceStore(RecordingStore(mapOf(StorageKeys.ThemeChoice to "light"))).choice.value,
        )
        assertEquals(
            ThemeChoice.System,
            ThemeChoiceStore(RecordingStore(mapOf(StorageKeys.ThemeChoice to "sepia"))).choice.value,
        )
    }

    @Test
    fun choosingWritesTheChoiceAndPublishesIt() {
        val backing = RecordingStore()
        val store = ThemeChoiceStore(backing)

        store.set(ThemeChoice.Dark)

        assertEquals(ThemeChoice.Dark, store.choice.value)
        assertEquals("dark", backing.values[StorageKeys.ThemeChoice])
        assertEquals(ThemeChoice.Dark, ThemeChoiceStore(backing).choice.value)
    }

    @Test
    fun onlySystemFollowsTheDevice() {
        assertEquals(HaloScheme.Dark, ThemeChoice.System.resolve(systemIsDark = true))
        assertEquals(HaloScheme.Light, ThemeChoice.System.resolve(systemIsDark = false))
        assertEquals(HaloScheme.Light, ThemeChoice.Light.resolve(systemIsDark = true))
        assertEquals(HaloScheme.Dark, ThemeChoice.Dark.resolve(systemIsDark = false))
    }
}
