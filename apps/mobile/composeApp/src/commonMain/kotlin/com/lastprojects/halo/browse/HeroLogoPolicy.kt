package com.lastprojects.halo.browse

/**
 * How a title's logo is drawn, as the desktop app decides it
 * (`apps/desktop/core/browse/HeroLogoPolicy`). Logos are made for dark art, so
 * on the light page a light logo would vanish: it is drawn in the page's ink
 * instead, or, when it is a picture rather than a mark, the name is shown.
 * On the dark page only a black logo would vanish, and takes the ink too.
 */
enum class HeroLogoTreatment { Original, Inked, Name }

object HeroLogoPolicy {
    /** Above this mean luminance a logo is light. */
    const val LightMaxLuminance = 0.55

    /**
     * Below this mean luminance a logo is black. Dark reds and black letters
     * with a coloured outline, which read well on a dark page, start at 0.08.
     */
    const val BlackMaxLuminance = 0.05

    /** A logo covering more of its box than this is a picture, not a mark. */
    const val InkMaxCoverage = 0.9

    /** Below this share of visible pixels a logo is too faint to judge. */
    private const val MinimumCoverage = 0.002

    /**
     * The mean Rec. 709 luma of straight-alpha ARGB pixels (as a Compose
     * `PixelMap` holds them), each weighed by its opacity. Null when there are
     * no pixels or almost nothing is visible.
     */
    fun luminance(argb: IntArray): Double? {
        if (argb.isEmpty()) return null
        var weighted = 0.0
        var weight = 0.0
        for (pixel in argb) {
            val alpha = alphaOf(pixel)
            if (alpha <= 0.0) continue
            val red = (pixel ushr 16 and 0xFF).toDouble()
            val green = (pixel ushr 8 and 0xFF).toDouble()
            val blue = (pixel and 0xFF).toDouble()
            val luma = (0.2126 * red + 0.7152 * green + 0.0722 * blue) / 255.0
            weighted += luma * alpha
            weight += alpha
        }
        if (weight <= 0.0 || weight / argb.size < MinimumCoverage) return null
        return weighted / weight
    }

    /** The mean opacity of ARGB pixels; null when there are none. */
    fun coverage(argb: IntArray): Double? {
        if (argb.isEmpty()) return null
        var opacity = 0.0
        for (pixel in argb) opacity += alphaOf(pixel)
        return opacity / argb.size
    }

    fun choose(luminance: Double?, coverage: Double?, lightTheme: Boolean): HeroLogoTreatment {
        val isMark = coverage != null && coverage <= InkMaxCoverage
        if (!lightTheme) {
            val isBlack = luminance != null && luminance < BlackMaxLuminance
            return if (isBlack && isMark) HeroLogoTreatment.Inked else HeroLogoTreatment.Original
        }

        if (luminance == null) return HeroLogoTreatment.Name
        if (luminance <= LightMaxLuminance) return HeroLogoTreatment.Original
        return if (isMark) HeroLogoTreatment.Inked else HeroLogoTreatment.Name
    }

    private fun alphaOf(pixel: Int): Double = (pixel ushr 24 and 0xFF) / 255.0
}
