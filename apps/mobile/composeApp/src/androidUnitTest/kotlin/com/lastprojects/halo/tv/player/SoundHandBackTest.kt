package com.lastprojects.halo.tv.player

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull

class SoundHandBackTest {
    private fun handBack(
        audio: String? = "eac3",
        subtitle: String? = null,
        styling: Boolean = false,
        hidden: List<String?> = emptyList(),
        wanted: List<String> = emptyList(),
        addon: Set<String> = emptySet(),
    ) = soundHandBack(
        audioCodec = audio,
        subtitleCodec = subtitle,
        subtitleSelected = subtitle != null,
        keepScriptStyling = styling,
        hiddenSubtitleLanguages = hidden,
        wantedSubtitleLanguages = wanted,
        addonHas = { it in addon },
    )

    @Test
    fun aDolbyFileWithTextSubtitlesStays() {
        assertNull(handBack())
        assertNull(handBack(audio = "ac3", subtitle = "subrip"))
        // Script subtitles drawn as plain text lose nothing the viewer kept.
        assertNull(handBack(subtitle = "ass", styling = false))
    }

    @Test
    fun aFileWhoseSoundIsNotDolbyGoesBack() {
        assertEquals(SoundHandBack.NoDolbySound, handBack(audio = "dts"))
        assertEquals(SoundHandBack.NoDolbySound, handBack(audio = "truehd"))
        assertEquals(SoundHandBack.NoDolbySound, handBack(audio = null))
    }

    @Test
    fun keptScriptStylingGoesBack() {
        assertEquals(SoundHandBack.StyledSubtitle, handBack(subtitle = "ass", styling = true))
    }

    @Test
    fun aWantedLanguageOnlyInPicturesGoesBackUnlessAnAddonHasIt() {
        assertEquals(SoundHandBack.PictureSubtitleWanted, handBack(hidden = listOf("eng"), wanted = listOf("eng")))
        assertNull(handBack(hidden = listOf("eng"), wanted = listOf("eng"), addon = setOf("eng")))
        // Pictures in a language nobody asked for change nothing.
        assertNull(handBack(hidden = listOf("fre"), wanted = listOf("eng")))
        assertNull(handBack(hidden = listOf("eng"), wanted = emptyList()))
    }
}
