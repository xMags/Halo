package com.lastprojects.halo.screens.player

import com.lastprojects.halo.api.MetaDetail
import com.lastprojects.halo.api.MetaVideo
import com.lastprojects.halo.api.NextEpisodeResult
import com.lastprojects.halo.api.PlaybackNotice
import com.lastprojects.halo.api.Stream
import com.lastprojects.halo.browse.BrowseApi
import com.lastprojects.halo.browse.browseApi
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
import io.ktor.http.HttpStatusCode
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.test.TestScope
import kotlinx.coroutines.test.runTest
import okio.Path.Companion.toPath
import okio.fakefilesystem.FakeFileSystem
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertIs
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** The release being watched, offered for the second episode by the same addon. */
private const val SameRelease = """{"results":[{"addon":{"id":"addon-1","name":"Acme"},"streams":[
    {"url":"https://a.test/e2.mkv","behaviorHints":{"bingeGroup":"show|1080p"}}]}],"errors":[]}"""

/** Which source another episode plays from: its download, a stream, or nothing. */
class SavedEpisodesTest {

    private val streaming = PlaybackContext(
        url = "https://a.test/e1.mkv",
        type = "series",
        metaId = "tt9",
        videoId = "tt9:1:1",
        showTitle = "Show",
        episodeTag = "S01E01",
        addonId = "addon-1",
        bingeGroup = "show|1080p",
    )
    private val offline = streaming.copy(url = "/downloads/e1.mkv", isDownload = true)

    private val second = MetaVideo(id = "tt9:1:2", season = 1, episode = 2)
    private val third = MetaVideo(id = "tt9:1:3", season = 1, episode = 3)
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

    @Test
    fun anEpisodeChosenFromTheListPlaysItsDownload() = runTest {
        val api = browseApi { SameRelease }

        val choice = resolveEpisodePlayback(api.client, downloads(saved(2)), streaming, second)

        val context = assertIs<EpisodeChoice.Resolved>(choice).context
        assertEquals("/downloads/e2.mkv", context.url)
        assertEquals("/downloads/e2.srt", context.localSubtitlePath)
        assertTrue(context.isDownload)
        assertEquals(emptyList(), api.requests)
    }

    @Test
    fun anEpisodeWithNoDownloadStreamsEvenWhenChosenDuringOne() = runTest {
        val watching = offline.copy(localSubtitlePath = "/downloads/e1.srt", localSubtitleLang = "eng")
        val unfinished = downloads(saved(2, DownloadStatus.Paused))

        val choice = resolveEpisodePlayback(browseApi { SameRelease }.client, unfinished, watching, second)

        val context = assertIs<EpisodeChoice.Resolved>(choice).context
        assertEquals("https://a.test/e2.mkv", context.url)
        assertFalse(context.isDownload)
        assertNull(context.localSubtitlePath)
        assertNull(context.localSubtitleLang)
    }

    @Test
    fun anEpisodeWithNeitherAsksForASource() = runTest {
        val unreachable = BrowseApi { HttpStatusCode.BadGateway to "{}" }

        val choice = resolveEpisodePlayback(unreachable.client, downloads(), streaming, second)

        assertEquals("tt9:1:2", assertIs<EpisodeChoice.NeedsSource>(choice).videoId)
    }

    @Test
    fun theEpisodeListMarksOnlyFinishedDownloads() = runTest {
        val meta = MetaDetail(id = "tt9", type = "series", name = "Show", videos = listOf(second, third))
        val saved = downloads(saved(2), saved(3, DownloadStatus.Paused)).savedVideoIds().first()

        val episodes = playerEpisodes(meta, "tt9:1:2", watchStates = null, savedVideoIds = saved)

        assertEquals(listOf(true, false), episodes.map { it.downloaded })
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
