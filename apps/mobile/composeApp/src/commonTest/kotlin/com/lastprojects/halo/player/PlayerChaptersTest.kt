package com.lastprojects.halo.player

import com.lastprojects.halo.screens.player.chapterMarkFractions
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

/** The desktop's chapter cases, one for one. */
class PlayerChaptersTest {
    private val chapters = usableChapters(
        listOf(
            PlayerChapter(600.0, " Act two "),
            PlayerChapter(0.0, "Opening"),
            PlayerChapter(600.4, "Too close"),
            PlayerChapter(Double.NaN, "Broken"),
            PlayerChapter(-5.0, "Before"),
            PlayerChapter(2400.0, ""),
            PlayerChapter(3700.0, "Past the end"),
        ),
        durationSeconds = 3600.0,
    )

    @Test
    fun onlyRealOrderedSpacedChaptersAreKeptAndEachIsNamed() {
        assertEquals(
            listOf(PlayerChapter(0.0, "Opening"), PlayerChapter(600.0, "Act two"), PlayerChapter(2400.0, "Chapter 3")),
            chapters,
        )
        // mpv's stand-in for a missing name is no name.
        assertEquals(
            listOf(PlayerChapter(0.0, "Chapter 1"), PlayerChapter(60.0, "Chapter 2")),
            usableChapters(listOf(PlayerChapter(0.0, "(unnamed)"), PlayerChapter(60.0, "(unnamed)")), 3600.0),
        )
        // One chapter marks nothing.
        assertTrue(usableChapters(listOf(PlayerChapter(0.0, "All")), 3600.0).isEmpty())
        // The length not known yet: none are dropped for it.
        assertEquals(2, usableChapters(listOf(PlayerChapter(0.0, "A"), PlayerChapter(5000.0, "B")), 0.0).size)
        assertEquals(2, usableChapters(listOf(PlayerChapter(0.0, "A"), PlayerChapter(5000.0, "B")), null).size)
    }

    @Test
    fun theChapterPlayingIsTheLastToStartAtOrBeforeTheMoment() {
        assertEquals(0, chapterAt(chapters, 0.0))
        assertEquals(0, chapterAt(chapters, 599.9))
        assertEquals(1, chapterAt(chapters, 600.0))
        assertEquals(2, chapterAt(chapters, 9999.0))
        assertEquals(-1, chapterAt(emptyList(), 10.0))
        assertEquals(-1, chapterAt(listOf(PlayerChapter(30.0, "Late"), PlayerChapter(60.0, "Later")), 10.0))
    }

    @Test
    fun marksSitWhereEachLaterChapterStartsOnceTheLengthIsKnown() {
        assertEquals(listOf(600f / 3600f, 2400f / 3600f), chapterMarkFractions(chapters, 3600.0))
        assertTrue(chapterMarkFractions(chapters, null).isEmpty())
    }
}
