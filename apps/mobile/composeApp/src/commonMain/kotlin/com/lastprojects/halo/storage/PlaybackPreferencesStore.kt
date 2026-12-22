package com.lastprojects.halo.storage

import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow

/** How far the player's skip buttons and double-taps jump. */
internal val SeekStepChoices: List<Int> = listOf(5, 10, 15, 30)

/** The step until the viewer picks another. */
internal const val DefaultSeekStepSeconds = 10

/**
 * Playback choices that belong to this device, as on the desktop: whether a
 * video opens where it was left, whether the player shows the picture's
 * quality, and how far a skip jumps. Never synced, so a phone and a TV on one
 * account can differ.
 *
 * Read once at construction and held in state flows that Settings, the title
 * page and the player collect, so a change shows at once. Main thread only.
 */
internal class PlaybackPreferencesStore(private val store: KeyValueStore) {
    private val resume = MutableStateFlow(store.read(StorageKeys.ResumePlayback) != "false")
    private val badge = MutableStateFlow(store.read(StorageKeys.QualityBadge) != "false")
    private val step = MutableStateFlow(seekStepOf(store.read(StorageKeys.SeekStep)))

    /** Off, every video starts from its beginning and the title page says Play. */
    val resumePlayback: StateFlow<Boolean> = resume.asStateFlow()

    /** Off, no quality badge is drawn over a playing video; lists and title pages keep theirs. */
    val qualityBadge: StateFlow<Boolean> = badge.asStateFlow()

    /** One of [SeekStepChoices]. */
    val seekStepSeconds: StateFlow<Int> = step.asStateFlow()

    fun setResumePlayback(enabled: Boolean) {
        if (resume.value == enabled) return
        store.write(StorageKeys.ResumePlayback, enabled.toString())
        resume.value = enabled
    }

    fun setQualityBadge(enabled: Boolean) {
        if (badge.value == enabled) return
        store.write(StorageKeys.QualityBadge, enabled.toString())
        badge.value = enabled
    }

    /** Ignores a value outside [SeekStepChoices]: the store never holds one. */
    fun setSeekStepSeconds(seconds: Int) {
        if (seconds !in SeekStepChoices || step.value == seconds) return
        store.write(StorageKeys.SeekStep, seconds.toString())
        step.value = seconds
    }
}

/** A stored step, or the default when it is missing or not one of the choices. */
internal fun seekStepOf(stored: String?): Int =
    stored?.toIntOrNull()?.takeIf { it in SeekStepChoices } ?: DefaultSeekStepSeconds
