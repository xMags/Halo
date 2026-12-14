package com.lastprojects.halo.storage

import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import com.lastprojects.halo.ui.HaloScheme

/** Which palette the person asked for. [System] follows the device's own light or dark setting. */
enum class ThemeChoice(val wire: String) {
    System("system"),
    Light("light"),
    Dark("dark"),
    ;

    /** The scheme this choice draws in, given whether the device is set to dark. */
    fun resolve(systemIsDark: Boolean): HaloScheme = when (this) {
        System -> if (systemIsDark) HaloScheme.Dark else HaloScheme.Light
        Light -> HaloScheme.Light
        Dark -> HaloScheme.Dark
    }

    companion object {
        fun fromWire(value: String?): ThemeChoice? = entries.firstOrNull { it.wire == value }
    }
}

/**
 * The theme choice of this device. Device-local and never synced, as on the
 * desktop: a phone read in bed and a PC by a window want different schemes.
 *
 * Read once at construction and then held in [choice], which the app root
 * collects, so a change in Settings repaints at once. Main thread only, like
 * the composition that owns it.
 */
class ThemeChoiceStore(private val store: KeyValueStore) {
    private val state = MutableStateFlow(ThemeChoice.fromWire(store.read(StorageKeys.ThemeChoice)) ?: ThemeChoice.System)

    val choice: StateFlow<ThemeChoice> = state.asStateFlow()

    fun set(choice: ThemeChoice) {
        if (state.value == choice) return
        store.write(StorageKeys.ThemeChoice, choice.wire)
        state.value = choice
    }
}
