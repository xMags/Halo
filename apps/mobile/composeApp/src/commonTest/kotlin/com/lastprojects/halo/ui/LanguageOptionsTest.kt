package com.lastprojects.halo.ui

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertTrue

class LanguageOptionsTest {
    @Test
    fun labelsCanonicalAndAliasCodes() {
        assertEquals("English", languageLabel("eng"))
        assertEquals("German", languageLabel("DEU"))
        assertEquals("Portuguese (BR)", languageLabel("pob"))
        assertEquals("unknown", languageLabel("unknown"))
    }

    @Test
    fun labelsTwoLetterAndRegionTagsAsFilesWriteThem() {
        assertEquals("English", languageLabel("en"))
        assertEquals("Russian", languageLabel("ru"))
        assertEquals("English", languageLabel("en-US"))
        assertEquals("Portuguese (BR)", languageLabel("pt-BR"))
        assertEquals("Portuguese", languageLabel("pt"))
        // A tag no rule knows is shown as it came.
        assertEquals("xx", languageLabel("xx"))
    }

    @Test
    fun aTrackTaggedWithARegionMatchesTheLanguagePreference() {
        assertTrue(languageMatches("en-US", "eng"))
        assertTrue(languageMatches("EN_gb", "eng"))
        assertTrue(languageMatches("en", "eng"))
        assertFalse(languageMatches("por", "eng"))
        assertFalse(languageMatches("und", "eng"))
    }

    @Test
    fun hindiAndBengaliMatchHoweverTheTrackIsTagged() {
        assertTrue(languageMatches("hi", "hin"))
        assertTrue(languageMatches("bn-IN", "ben"))
        assertFalse(languageMatches("hin", "ben"))
        assertEquals("Bengali", languageLabel("bn"))
    }

    @Test
    fun southIndianAndOtherIndianLanguagesHaveNames() {
        assertEquals("Tamil", languageLabel("ta"))
        assertEquals("Telugu", languageLabel("tel"))
        assertEquals("Kannada", languageLabel("kn-IN"))
        assertTrue(languageMatches("ml", "mal"))
        assertFalse(languageMatches("ta", "tel"))
        assertEquals(listOf("tam", "ta"), languageCodeVariants("tam"))
    }

    @Test
    fun brazilianPortugueseStaysApartFromPortuguese() {
        assertTrue(languageMatches("pt-BR", "pob"))
        assertTrue(languageMatches("pt", "por"))
        assertFalse(languageMatches("pt-BR", "por"))
    }

    @Test
    fun aPreferenceListsEverySpellingOfItsLanguageItsOwnFirst() {
        assertEquals(listOf("eng", "en"), languageCodeVariants("eng"))
        assertEquals(listOf("ger", "de", "deu"), languageCodeVariants("ger"))
        assertEquals(listOf("pob", "pb", "pt-br"), languageCodeVariants("pob"))
        assertEquals(listOf("hin", "hi"), languageCodeVariants("hin"))
        assertEquals(listOf("ben", "bn"), languageCodeVariants("ben"))
        // A language outside the folded pairs is still named by its own code.
        assertEquals(listOf("tha"), languageCodeVariants("tha"))
        assertEquals(emptyList(), languageCodeVariants(null))
        assertEquals(emptyList(), languageCodeVariants(" "))
    }

    @Test
    fun pickerOptionsHaveUniqueCanonicalCodes() {
        assertEquals(LanguageOptions.size, LanguageOptions.map { it.code }.toSet().size)
        assertTrue(LanguageOptions.all { it.code.isNotBlank() && it.label.isNotBlank() })
    }
}
