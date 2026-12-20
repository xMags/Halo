package com.lastprojects.halo.tv.player

import java.util.Locale
import com.lastprojects.halo.storage.KeyValueStore

/** `v1`, then one [sourceFingerprint] per line, oldest first, with its frame rate after a space when known. */
internal fun encodeSoundSources(sources: Map<String, Double?>): String =
    (listOf("v1") + sources.map { (fingerprint, rate) -> if (rate == null) fingerprint else "$fingerprint ${"%.3f".format(Locale.ROOT, rate)}" })
        .joinToString("\n")

/** Empty for nothing stored or anything malformed, which is then ignored as a whole. */
internal fun decodeSoundSources(text: String?): Map<String, Double?> {
    val lines = text?.split('\n') ?: return emptyMap()
    if (lines.firstOrNull() != "v1") return emptyMap()
    val sources = LinkedHashMap<String, Double?>()
    for (line in lines.drop(1)) {
        val parts = line.split(' ')
        if (parts.size > 2 || !FingerprintShape.matches(parts[0])) return emptyMap()
        val rate = parts.getOrNull(1)?.let { it.toDoubleOrNull()?.takeIf(::usableRate) ?: return emptyMap() }
        sources[parts[0]] = rate
    }
    return sources
}

private val FingerprintShape = Regex("[0-9a-f]{64}")

private fun usableRate(rate: Double): Boolean = rate.isFinite() && rate > 0 && rate < 1000

/**
 * The sources this TV handed to the second engine for their sound, so the
 * next opening of one (a resume, Continue watching) starts there at once
 * even when its naming says nothing of its sound ([sourceSoundHint]), with
 * the frame rate it was seen at, so the display mode is set before its first
 * picture rather than measured from the frames.
 *
 * Only on this device, never synced, by [sourceFingerprint] (a source's URL
 * carries account keys and is never stored), the newest [maxKept] kept.
 * Whether a source starts in the second engine is still decided by what the
 * output has shown ([TvSecondEngineSound.startsHere]): this only says the
 * file's sound is one that goes there.
 *
 * Thread-safe; writes run outside the state lock, the last one current.
 */
internal class SoundSourceMemory(
    private val store: KeyValueStore,
    private val maxKept: Int = 500,
) {
    private val lock = Any()
    private val writeLock = Any()
    private var loaded = false
    private val sources = LinkedHashMap<String, Double?>()

    fun contains(url: String): Boolean = synchronized(lock) {
        load()
        sourceFingerprint(url) in sources
    }

    /** The rate [url] was seen at, null when it is not remembered or its rate was not known. */
    fun frameRateFor(url: String): Double? = synchronized(lock) {
        load()
        sources[sourceFingerprint(url)]
    }

    /** Remembers [url], with [frameRate] when known; a known rate is kept when a later call knows none. */
    fun remember(url: String, frameRate: Double? = null) {
        val fingerprint = sourceFingerprint(url)
        synchronized(lock) {
            load()
            val rate = frameRate?.takeIf(::usableRate) ?: sources[fingerprint]
            sources.remove(fingerprint)
            sources[fingerprint] = rate
            while (sources.size > maxKept) sources.remove(sources.keys.first())
        }
        persist()
    }

    fun forget(url: String) {
        val removed = synchronized(lock) {
            load()
            val fingerprint = sourceFingerprint(url)
            if (fingerprint in sources) {
                sources.remove(fingerprint)
                true
            } else {
                false
            }
        }
        if (removed) persist()
    }

    private fun load() {
        if (loaded) return
        loaded = true
        sources.putAll(decodeSoundSources(runCatching { store.read(StoreKey) }.getOrNull()))
    }

    private fun persist() {
        synchronized(writeLock) {
            val text = synchronized(lock) { if (sources.isEmpty()) null else encodeSoundSources(LinkedHashMap(sources)) }
            runCatching { if (text == null) store.delete(StoreKey) else store.write(StoreKey, text) }
        }
    }

    private companion object {
        const val StoreKey = "halo.tv.soundSources.v1"
    }
}
