package com.lastprojects.halo.browse

import kotlin.math.abs
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** The desktop's `tst_hero_logo_policy.cpp` cases, one for one. */
class HeroLogoPolicyTest {
    private fun pixels(count: Int, red: Int, green: Int, blue: Int, alpha: Int): IntArray =
        IntArray(count) { (alpha shl 24) or (red shl 16) or (green shl 8) or blue }

    private fun near(actual: Double?, expected: Double) {
        assertTrue(actual != null && abs(actual - expected) < 0.001, "expected $expected, got $actual")
    }

    @Test
    fun luminanceWeighsVisiblePixelsByOpacity() {
        near(HeroLogoPolicy.luminance(pixels(4, 255, 255, 255, 255)), 1.0)
        near(HeroLogoPolicy.luminance(pixels(4, 0, 0, 0, 255)), 0.0)
        // Clear pixels count for nothing, whatever colour they hold.
        near(HeroLogoPolicy.luminance(pixels(1, 255, 255, 255, 255) + pixels(3, 0, 0, 0, 0)), 1.0)
        // Half white at full opacity, half black at a third: mostly white.
        near(HeroLogoPolicy.luminance(pixels(1, 255, 255, 255, 255) + pixels(1, 0, 0, 0, 85)), 0.75)
    }

    @Test
    fun aFaintOrEmptyLogoCannotBeJudged() {
        assertNull(HeroLogoPolicy.luminance(pixels(1000, 255, 255, 255, 0)))
        assertNull(HeroLogoPolicy.luminance(IntArray(0)))
        assertNull(HeroLogoPolicy.coverage(IntArray(0)))
    }

    @Test
    fun coverageIsTheMeanOpacity() {
        assertEquals(1.0, HeroLogoPolicy.coverage(pixels(4, 255, 255, 255, 255)))
        assertEquals(0.25, HeroLogoPolicy.coverage(pixels(1, 255, 255, 255, 255) + pixels(3, 0, 0, 0, 0)))
    }

    @Test
    fun theDarkThemeShowsALogoAsDrawn() {
        assertEquals(HeroLogoTreatment.Original, HeroLogoPolicy.choose(1.0, 0.3, lightTheme = false))
        assertEquals(HeroLogoTreatment.Original, HeroLogoPolicy.choose(null, null, lightTheme = false))
        // A dark red, and black letters in a red outline.
        assertEquals(HeroLogoTreatment.Original, HeroLogoPolicy.choose(0.084, 0.3, lightTheme = false))
        assertEquals(HeroLogoTreatment.Original, HeroLogoPolicy.choose(0.05, 0.3, lightTheme = false))
    }

    @Test
    fun theDarkThemeInksABlackLogoButNotABlackPicture() {
        assertEquals(HeroLogoTreatment.Inked, HeroLogoPolicy.choose(0.011, 0.17, lightTheme = false))
        assertEquals(HeroLogoTreatment.Inked, HeroLogoPolicy.choose(0.0, 0.9, lightTheme = false))
        assertEquals(HeroLogoTreatment.Original, HeroLogoPolicy.choose(0.011, 0.95, lightTheme = false))
        assertEquals(HeroLogoTreatment.Original, HeroLogoPolicy.choose(0.011, null, lightTheme = false))
    }

    @Test
    fun theLightThemeKeepsDarkInksLightAndNamesTheRest() {
        assertEquals(HeroLogoTreatment.Original, HeroLogoPolicy.choose(0.2, 0.3, lightTheme = true))
        assertEquals(HeroLogoTreatment.Original, HeroLogoPolicy.choose(0.55, 0.3, lightTheme = true))
        assertEquals(HeroLogoTreatment.Inked, HeroLogoPolicy.choose(0.9, 0.3, lightTheme = true))
        assertEquals(HeroLogoTreatment.Inked, HeroLogoPolicy.choose(0.9, 0.9, lightTheme = true))
        assertEquals(HeroLogoTreatment.Name, HeroLogoPolicy.choose(0.9, 0.95, lightTheme = true))
        assertEquals(HeroLogoTreatment.Name, HeroLogoPolicy.choose(0.9, null, lightTheme = true))
        assertEquals(HeroLogoTreatment.Name, HeroLogoPolicy.choose(null, 0.3, lightTheme = true))
    }
}
