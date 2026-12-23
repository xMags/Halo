package com.lastprojects.halo.screens.player

import com.lastprojects.halo.api.MetaVideo
import com.lastprojects.halo.api.NextEpisodeResult
import com.lastprojects.halo.api.PlaybackNotice
import com.lastprojects.halo.api.Stream
import com.lastprojects.halo.downloads.DeviceDownloadRuntime
import com.lastprojects.halo.downloads.DownloadEntry
import com.lastprojects.halo.downloads.DownloadIndex
import com.lastprojects.halo.downloads.DownloadStatus
import com.lastprojects.halo.downloads.DownloadSubtitle
import com.lastprojects.halo.downloads.FakeBackgroundDownloadPort
import com.lastprojects.halo.downloads.FakeDownloadStorage
import com.lastprojects.halo.downloads.FakeDownloadVault
import com.lastprojects.halo.downloads.entry
import com.lastprojects.halo.downloads.media
import com.lastprojects.halo.sync.FakeClock
import com.lastprojects.halo.sync.FakeStore
import kotlinx.coroutines.test.TestScope
import kotlinx.coroutines.test.runTest
import okio.Path.Companion.toPath
import okio.fakefilesystem.FakeFileSystem
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** Which source the next episode plays from: its download, a stream, or nothing. */
class SavedEpisodesTest {

    private val streaming = PlaybackContext(
        url = "https://a.test/e1.mkv",
        type = "series",
        metaId = "tt9",
        videoId = "tt9:1:1",
        showTitle = "Show",
        episodeTag = "S01E01",
        addonId = "addon-1",
    )
    private val offline = streaming.copy(url = "/downloads/e1.mkv", isDownload = true)

    private val second = MetaVideo(id = "tt9:1:2", season = 1, episode = 2)
    private val secondStream = Stream(url = "https://a.test/e2.mkv")

    @Test
    fun aSavedNextEpisodePlaysFromItsFileInsteadOfStreaming() = runTest {
        val next = nextEpisode(streaming, NextEpisodeResult(second, secondStream), downloads(saved(2))).context

        assertEquals("/downloads/e2.mkv", next?.url)
        assertEquals("tt9:1:2", next?.videoId)
        assertEquals("S01E02", next?.episodeTag)
        assertEquals("/downloads/e2.srt", next?.localSubtitlePath)
        assertTrue(next?.isDownload == true)
    }

    @Test
    fun aSavedNextEpisodePlaysWhenThePlanHoldsItsStreamsBack() = runTest {
        val notice = PlaybackNotice(kind = "plays", title = "All plays used", text = "", label = "")
        val heldBack = NextEpisodeResult(second, notice = notice)

        val next = nextEpisode(streaming, heldBack, downloads(saved(2)))

        assertEquals("/downloads/e2.mkv", next.context?.url)
        assertNull(next.notice)
        assertEquals("All plays used", nextEpisode(streaming, heldBack, downloads()).notice?.title)
    }

    @Test
    fun anUnfinishedDownloadStillStreams() = runTest {
        val unfinished = downloads(saved(2, DownloadStatus.Paused))

        val next = nextEpisode(streaming, NextEpisodeResult(second, secondStream), unfinished).context

        assertEquals("https://a.test/e2.mkv", next?.url)
        assertEquals(false, next?.isDownload)
    }

    @Test
    fun onlyADownloadFollowsADownload() = runTest {
        val answer = NextEpisodeResult(second, secondStream)

        assertEquals(NextEpisode(), nextEpisode(offline, answer, downloads()))
        assertEquals("/downloads/e2.mkv", nextEpisode(offline, answer, downloads(saved(2))).context?.url)
    }

    @Test
    fun withNoAnswerTheVeryNextSavedEpisodeFollows() = runTest {
        assertEquals("/downloads/e2.mkv", nextEpisode(offline, null, downloads(saved(3), saved(2))).context?.url)
        // The second episode is missing: the third is not offered in its place.
        assertNull(nextEpisode(offline, null, downloads(saved(3))).context)
        // Another show's second episode is no next episode of this one.
        assertNull(nextEpisode(offline, null, downloads(saved(2, metaId = "tt8"))).context)
    }

    private fun saved(
        episode: Int,
        status: DownloadStatus = DownloadStatus.Done,
        metaId: String = "tt9",
    ): DownloadEntry = entry(
        videoId = "$metaId:1:$episode",
        status = status,
        fileName = "e$episode.mkv",
        subtitle = DownloadSubtitle(fileName = "e$episode.srt", lang = "eng"),
    ).copy(
        media = media(
            videoId = "$metaId:1:$episode",
            type = "series",
            metaId = metaId,
            showTitle = "Show",
            episodeTag = "S01E0$episode",
        ),
    )

    private fun TestScope.downloads(vararg entries: DownloadEntry): DeviceDownloadRuntime {
        val store = FakeStore()
        val vault = FakeDownloadVault()
        val index = DownloadIndex(store, vault)
        index.write(entries.toList())

        return DeviceDownloadRuntime(
            index = index,
            storage = FakeDownloadStorage(),
            port = FakeBackgroundDownloadPort(),
            vault = vault,
            clock = FakeClock(),
            scope = backgroundScope,
            fileSystem = FakeFileSystem().apply { createDirectories("/downloads".toPath()) },
        )
    }
}
