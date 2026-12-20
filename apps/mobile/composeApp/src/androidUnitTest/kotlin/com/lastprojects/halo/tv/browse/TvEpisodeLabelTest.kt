package com.lastprojects.halo.tv.browse

import kotlin.test.Test
import kotlin.test.assertEquals

class TvEpisodeLabelTest {
    @Test
    fun aTagOnItsOwnLosesItsPadding() {
        assertEquals("S3 E5", episodeLabel("S03E05"))
        assertEquals("S12 E104", episodeLabel("S12E104"))
        assertEquals("Pilot", episodeLabel("Pilot"))
    }

    @Test
    fun tagsInsideSharedTextAreRewrittenAndTheRestKept() {
        assertEquals("Resume S1 E1", withEpisodeLabels("Resume S01E01"))
        assertEquals("PERCY JACKSON · S1 E1", withEpisodeLabels("PERCY JACKSON · S01E01"))
        assertEquals("Play", withEpisodeLabels("Play"))
        // Part of a longer word is not an episode tag.
        assertEquals("XS01E01", withEpisodeLabels("XS01E01"))
    }
}
