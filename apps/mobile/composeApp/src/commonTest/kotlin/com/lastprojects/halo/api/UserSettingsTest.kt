package com.lastprojects.halo.api

import kotlinx.serialization.encodeToString
import kotlin.test.Test
import kotlin.test.assertContains
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNull
import kotlin.test.assertTrue

class UserSettingsTest {
    @Test
    fun readsKnownPreferences() {
        val payload = HaloJson.decodeFromString<SettingsPayload>(
            """
            {"value":{"preferredAudioLang":"eng","subtitleScalePercent":140,
            "videoFitMode":"contain","subtitleOutline":"thick","subtitleShadow":false,
            "playbackRate":1.5,"autoplayNextEpisode":true},"updatedAt":1730000000000}
            """.trimIndent(),
        )

        val settings = payload.value
        assertEquals(1730000000000L, payload.updatedAt)
        assertEquals("eng", settings.preferredAudioLang)
        assertEquals(140, settings.subtitleScalePercent)
        assertEquals(VideoFitMode.Contain, settings.videoFitMode)
        assertEquals(SubtitleOutline.Thick, settings.subtitleOutline)
        assertEquals(false, settings.subtitleShadow)
        assertEquals(1.5, settings.playbackRate)
        assertEquals(true, settings.autoplayNextEpisode)
        assertNull(settings.preferredSubtitleLang)
    }

    @Test
    fun preservesUnknownPreferencesAcrossReadPatchWrite() {
        // The server stores this blob with unknown keys intact so an older
        // client cannot delete a newer one's settings. Dropping them here
        // would defeat that from the client side instead.
        val stored = """{"value":{"preferredAudioLang":"eng","desktopOnlySetting":"keep-me",
            "futureNested":{"a":1}},"updatedAt":1730000000000}""".trimIndent()

        val decoded = HaloJson.decodeFromString<SettingsPayload>(stored)
        val patched = decoded.copy(value = decoded.value.withSubtitleScalePercent(160))
        val encoded = HaloJson.encodeToString(patched)

        assertContains(encoded, "\"desktopOnlySetting\":\"keep-me\"")
        assertContains(encoded, "\"futureNested\":{\"a\":1}")
        assertContains(encoded, "\"subtitleScalePercent\":160")
        assertContains(encoded, "\"preferredAudioLang\":\"eng\"")
    }

    @Test
    fun clearingAPreferenceRemovesItsKeyOnly() {
        val settings = UserSettings.Empty
            .withPreferredAudioLang("eng")
            .withSubtitleFontFamily("Inter")

        val cleared = settings.withPreferredAudioLang(null)

        assertNull(cleared.preferredAudioLang)
        assertTrue("preferredAudioLang" !in cleared.raw)
        assertEquals("Inter", cleared.subtitleFontFamily)
    }

    @Test
    fun patchesAreIndependentOfEachOther() {
        // Two rapid toggles must build on each other rather than one dropping
        // the other's field.
        val merged = UserSettings.Empty
            .withSubtitleShadow(true)
            .withPlaybackRate(2.0)

        assertEquals(true, merged.subtitleShadow)
        assertEquals(2.0, merged.playbackRate)
    }

    @Test
    fun readsWronglyTypedValuesAsAbsent() {
        // A value of an unexpected type falls back to the caller's default
        // instead of failing the whole settings load.
        val settings = HaloJson.decodeFromString<SettingsPayload>(
            """{"value":{"subtitleScalePercent":"very big","subtitleShadow":{"nested":true}},
               "updatedAt":1}""".trimIndent(),
        ).value

        assertNull(settings.subtitleScalePercent)
        assertNull(settings.subtitleShadow)
    }

    @Test
    fun readsUnknownEnumValuesAsAbsent() {
        val settings = HaloJson.decodeFromString<SettingsPayload>(
            """{"value":{"videoFitMode":"stretch","subtitleOutline":"extra-thick"},"updatedAt":1}""",
        ).value

        assertNull(settings.videoFitMode)
        assertNull(settings.subtitleOutline)
    }

    @Test
    fun readsAndWritesTheSecondLanguageAndSubtitleLookSettings() {
        val settings = HaloJson.decodeFromString<SettingsPayload>(
            """{"value":{"secondaryAudioLang":"hin","secondarySubtitleLang":"ben",
               "subtitlePreferredOnly":true,"subtitleColor":"yellow","subtitleBackground":true,
               "subtitlePositionPercent":12},"updatedAt":1}""".trimIndent(),
        ).value

        assertEquals("hin", settings.secondaryAudioLang)
        assertEquals("ben", settings.secondarySubtitleLang)
        assertEquals(true, settings.subtitlePreferredOnly)
        assertEquals(SubtitleColor.Yellow, settings.subtitleColor)
        assertEquals(true, settings.subtitleBackground)
        assertEquals(12, settings.subtitlePositionPercent)

        val written = UserSettings.Empty
            .withSecondaryAudioLang("hin")
            .withSecondarySubtitleLang("ben")
            .withSubtitlePreferredOnly(true)
            .withSubtitleColor(SubtitleColor.Grey)
            .withSubtitleBackground(false)
            .withSubtitlePositionPercent(30)
        val encoded = HaloJson.encodeToString(written)
        assertContains(encoded, "\"secondaryAudioLang\":\"hin\"")
        assertContains(encoded, "\"secondarySubtitleLang\":\"ben\"")
        assertContains(encoded, "\"subtitlePreferredOnly\":true")
        assertContains(encoded, "\"subtitleColor\":\"grey\"")
        assertContains(encoded, "\"subtitleBackground\":false")
        assertContains(encoded, "\"subtitlePositionPercent\":30")

        val cleared = written.withSubtitleColor(null)
        assertTrue("subtitleColor" !in cleared.raw)
        assertNull(HaloJson.decodeFromString<SettingsPayload>(
            """{"value":{"subtitleColor":"purple"},"updatedAt":1}""",
        ).value.subtitleColor)
    }

    @Test
    fun missingSettingsBlobReadsAsEmpty() {
        // A user who has never saved settings gets {"value":{},"updatedAt":0}.
        val payload = HaloJson.decodeFromString<SettingsPayload>("""{"value":{},"updatedAt":0}""")

        assertEquals(UserSettings.Empty, payload.value)
        assertNull(payload.value.playbackRate)
    }

    @Test
    fun keepsTheAddonsForEveryoneTheViewerTookOffHome() {
        val decoded = HaloJson.decodeFromString<SettingsPayload>(
            """{"value":{"hiddenGlobalCatalogs":["g1",7,"g2"],"other":"keep"},"updatedAt":1}""",
        ).value
        // A value of the wrong type is skipped, not fatal.
        assertEquals(setOf("g1", "g2"), decoded.hiddenGlobalCatalogs)

        val shown = decoded.withGlobalCatalogsHidden("g1", hidden = false).withGlobalCatalogsHidden("g3", hidden = true)
        assertEquals(setOf("g2", "g3"), shown.hiddenGlobalCatalogs)
        assertContains(HaloJson.encodeToString(SettingsPayload(shown, 2)), "\"other\":\"keep\"")
        // Hiding one twice keeps a single copy.
        assertEquals(setOf("g2", "g3"), shown.withGlobalCatalogsHidden("g3", hidden = true).hiddenGlobalCatalogs)
        // With none left, the key goes rather than staying as an empty list.
        val none = shown.withGlobalCatalogsHidden("g2", false).withGlobalCatalogsHidden("g3", false)
        assertTrue("hiddenGlobalCatalogs" !in none.raw)
        assertEquals(emptySet(), UserSettings.Empty.hiddenGlobalCatalogs)
    }

    @Test
    fun theViewerTurnsAddonsOffButNotTheOnesHaloNeeds() {
        fun entry(id: String, manifestId: String = "m.$id") = AddonEntry(
            id = id,
            manifest = Manifest(
                id = manifestId,
                version = "1.0.0",
                name = id,
                resources = listOf(ManifestResource("stream")),
                types = listOf("movie"),
                catalogs = emptyList(),
            ),
            position = 0,
        )
        val addons = AddonsResponse(
            global = listOf(entry("g1"), entry("meta", "com.linvo.cinemeta")),
            user = listOf(entry("u1"), entry("subs", "org.stremio.opensubtitlesv3")),
        )
        val settings = UserSettings.Empty
            .withAddonDisabled("g1", true)
            .withAddonDisabled("u1", true)
            .withAddonDisabled("meta", true)
            .withAddonDisabled("subs", true)
        assertEquals(setOf("g1", "u1", "meta", "subs"), settings.disabledAddons)
        assertEquals(listOf("meta", "subs"), addons.effective(emptySet(), settings.disabledAddons).map { it.id })

        // Back on, and the last one back clears the key.
        val back = listOf("g1", "u1", "meta", "subs").fold(settings) { s, id -> s.withAddonDisabled(id, false) }
        assertEquals(emptySet(), back.disabledAddons)
        assertNull(back.raw["disabledAddons"])
    }

    @Test
    fun keepsTheTurnedOffListWithinWhatTheServerAccepts() {
        val full = (1..205).fold(UserSettings.Empty) { s, i -> s.withAddonDisabled("a$i", true) }
        assertEquals(200, full.disabledAddons.size)
        assertTrue("a205" in full.disabledAddons)
        assertFalse("a1" in full.disabledAddons)
    }

    @Test
    fun takesTheCatalogsOfHiddenAddonsForEveryoneOutOfTheEffectiveList() {
        fun entry(id: String) = AddonEntry(
            id = id,
            manifest = Manifest(
                id = "m.$id",
                version = "1.0.0",
                name = id,
                resources = listOf(ManifestResource("catalog")),
                types = listOf("movie"),
                catalogs = listOf(ManifestCatalog(type = "movie", id = "top")),
            ),
            position = 0,
        )
        val addons = AddonsResponse(global = listOf(entry("g1"), entry("g2")), user = listOf(entry("u1")))

        val effective = addons.effective(setOf("g1", "u1", "gone"))
        assertEquals(listOf("g1", "g2", "u1"), effective.map { it.id })
        // Only the global entry named is emptied; an own id in the list is ignored.
        assertEquals(listOf(0, 1, 1), effective.map { it.manifest.catalogs.size })
        assertEquals(addons.effective, addons.effective(emptySet()))
    }
}
