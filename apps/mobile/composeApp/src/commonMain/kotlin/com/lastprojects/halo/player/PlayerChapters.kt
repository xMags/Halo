package com.lastprojects.halo.player

/** One chapter of a video, as the file names it. */
data class PlayerChapter(
    /** Where it starts, in seconds. */
    val startSeconds: Double,
    val title: String,
)

/** What mpv calls a Matroska chapter the file gives no name. */
private const val MpvUnnamed = "(unnamed)"

/** Chapters closer together than this are one mark to the eye. */
private const val MinimumChapterGapSeconds = 1.0

/**
 * The chapters worth showing on a seek bar, from what the file says: in order
 * of time, each at a real moment before the end ([durationSeconds], when
 * known), none within a second of the one before, and each named ("Chapter 3"
 * when the file gives no name). None at all when fewer than two are left,
 * since one chapter marks nothing. The desktop's rule, to the letter.
 */
internal fun usableChapters(chapters: List<PlayerChapter>, durationSeconds: Double?): List<PlayerChapter> {
    val knownLength = durationSeconds != null && durationSeconds.isFinite() && durationSeconds > 0.0
    val sorted = chapters
        .filter { it.startSeconds.isFinite() && it.startSeconds >= 0.0 }
        .filter { !knownLength || it.startSeconds < durationSeconds!! }
        .sortedBy { it.startSeconds }
    val kept = mutableListOf<PlayerChapter>()
    for (chapter in sorted) {
        val previous = kept.lastOrNull()
        if (previous != null && chapter.startSeconds - previous.startSeconds < MinimumChapterGapSeconds) continue
        kept += chapter.copy(title = chapter.title.trim().takeUnless { it == MpvUnnamed }.orEmpty())
    }
    if (kept.size < 2) return emptyList()
    return kept.mapIndexed { index, chapter ->
        if (chapter.title.isEmpty()) chapter.copy(title = "Chapter ${index + 1}") else chapter
    }
}

/** The index of the chapter playing at [seconds], or -1 before the first. */
internal fun chapterAt(chapters: List<PlayerChapter>, seconds: Double): Int {
    // The last chapter that starts at or before the moment.
    var low = 0
    var high = chapters.size
    while (low < high) {
        val middle = (low + high) / 2
        if (chapters[middle].startSeconds <= seconds) low = middle + 1 else high = middle
    }
    return low - 1
}
