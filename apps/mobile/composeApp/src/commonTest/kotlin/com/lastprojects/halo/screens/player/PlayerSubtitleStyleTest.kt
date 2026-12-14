package com.lastprojects.halo.screens.player

import com.lastprojects.halo.api.SubtitleColor
import com.lastprojects.halo.api.SubtitleOutline
import com.lastprojects.halo.api.UserSettings
import com.lastprojects.halo.player.SubtitleStyle
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull

/**
 * The settings document is shared with the desktop client and stored with
 * unknown fields intact, so anything read out of it is another program's
 * output, not this one's. These cases are the readings that would otherwise
 * reach the renderer as a caption nobody can see.
 */
class PlayerSubtitleStyleTest {

    @Test
    fun emptySettingsProduceTheDesktopsDefaultAppearance() {
        val style = subtitleStyleOf(UserSettings.Empty)

        assertEquals(1.0, style.scale)
        assertNull(style.font)
        assertEquals(SubtitleStyle.DefaultOutlineWidthPixels, style.outlineWidthPixels)
        // Shadow unset is on, as the desktop applies it.
        assertEquals(2.0, style.shadowOffsetPixels)
        assertEquals(0.0, subtitleStyleOf(UserSettings.Empty.withSubtitleShadow(false)).shadowOffsetPixels)
    }

    @Test
    fun storedPreferencesAreTranslatedIntoRendererUnits() {
        val settings = UserSettings.Empty
            .withSubtitleScalePercent(150)
            .withSubtitleFontFamily("JetBrains Mono")
            .withSubtitleOutline(SubtitleOutline.Thin)
            .withSubtitleShadow(true)

        val style = subtitleStyleOf(settings)

        assertEquals(1.5, style.scale)
        assertEquals("JetBrains Mono", style.font)
        assertEquals(1.5, style.outlineWidthPixels)
        assertEquals(2.0, style.shadowOffsetPixels)
    }

    @Test
    fun outOfRangeScalesAreClampedToWhatTheSliderCanExpress() {
        assertEquals(2.0, subtitleStyleOf(UserSettings.Empty.withSubtitleScalePercent(4_000)).scale)
        assertEquals(0.5, subtitleStyleOf(UserSettings.Empty.withSubtitleScalePercent(-30)).scale)
    }

    @Test
    fun aBlankFontFamilyIsNoChoiceRatherThanAFontNamedNothing() {
        assertNull(subtitleStyleOf(UserSettings.Empty.withSubtitleFontFamily("   ")).font)
    }

    @Test
    fun noOutlineAndAnUnsetOutlineAreDifferentThings() {
        // "None" is a decision to draw no outline; absent means nobody decided,
        // which has to leave the renderer's own weight alone.
        assertEquals(0.0, outlineWidthPixels(SubtitleOutline.None))
        assertEquals(SubtitleStyle.DefaultOutlineWidthPixels, outlineWidthPixels(null))
        assertEquals(4.5, outlineWidthPixels(SubtitleOutline.Thick))
    }

    @Test
    fun writeBackTouchesOnlyTheTwoTheRailCanEdit() {
        val stored = UserSettings.Empty
            .withSubtitleOutline(SubtitleOutline.Thick)
            .withSubtitleShadow(true)
            .withPreferredSubtitleLang("jpn")

        val written = stored.withSubtitlePreference(SubtitlePreference(scale = 1.25, font = null))

        assertEquals(125, written.subtitleScalePercent)
        assertNull(written.subtitleFontFamily)
        // Everything the player never showed has to survive its write.
        assertEquals(SubtitleOutline.Thick, written.subtitleOutline)
        assertEquals(true, written.subtitleShadow)
        assertEquals("jpn", written.preferredSubtitleLang)
    }

    @Test
    fun theLookReadsTheDesktopsColoursBoxAndRaise() {
        val unset = subtitleStyleOf(UserSettings.Empty)
        assertEquals("#FFFFFF", unset.colorHex)
        assertEquals(false, unset.background)
        assertEquals(0, unset.raisePercent)

        val chosen = subtitleStyleOf(
            UserSettings.Empty
                .withSubtitleColor(SubtitleColor.Yellow)
                .withSubtitleBackground(true)
                .withSubtitlePositionPercent(12),
        )
        assertEquals("#FFE45C", chosen.colorHex)
        assertEquals(true, chosen.background)
        assertEquals(12, chosen.raisePercent)
        assertEquals("#C8C8C8", subtitleStyleOf(UserSettings.Empty.withSubtitleColor(SubtitleColor.Grey)).colorHex)
    }

    @Test
    fun aRaiseAnotherClientWroteOutOfRangeIsHeldToTheScale() {
        assertEquals(30, subtitleStyleOf(UserSettings.Empty.withSubtitlePositionPercent(90)).raisePercent)
        assertEquals(0, subtitleStyleOf(UserSettings.Empty.withSubtitlePositionPercent(-5)).raisePercent)
    }

    @Test
    fun theControlsLiftTheLineOnlyWhenItIsLowerThanThem() {
        assertEquals(10, subtitleLiftPercent(raisePercent = 10, chromeLiftPercent = 12, chromeVisible = false))
        assertEquals(12, subtitleLiftPercent(raisePercent = 10, chromeLiftPercent = 12, chromeVisible = true))
        assertEquals(25, subtitleLiftPercent(raisePercent = 25, chromeLiftPercent = 12, chromeVisible = true))
        assertEquals(0, subtitleLiftPercent(raisePercent = 0, chromeLiftPercent = 12, chromeVisible = false))
    }
}
