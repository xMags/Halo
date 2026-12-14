package com.lastprojects.halo.downloads

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNull
import kotlin.test.assertTrue

class DownloadPicturesTest {
    @Test
    fun eachPictureComesFromTheBestAddressThereIs() {
        val episode = media(metaId = "tt0903747", episodeTag = "S01E01").copy(
            episodeThumbnail = "https://episodes.test/still.jpg",
            background = "https://art.test/backdrop.jpg",
        )
        assertEquals("https://art.test/poster.jpg", downloadPictureSource(episode, DownloadPicture.Poster))
        // The episode's own still before the title's backdrop.
        assertEquals("https://episodes.test/still.jpg", downloadPictureSource(episode, DownloadPicture.Art))
        assertEquals("https://art.test/backdrop.jpg", downloadPictureSource(episode.copy(episodeThumbnail = null), DownloadPicture.Art))

        // Plain http and blank addresses are passed over for the IMDb id's pictures.
        val bare = media(metaId = "tt0903747").copy(poster = "http://art.test/p.jpg", background = " ")
        assertEquals("https://images.metahub.space/poster/medium/tt0903747/img", downloadPictureSource(bare, DownloadPicture.Poster))
        assertEquals("https://images.metahub.space/background/medium/tt0903747/img", downloadPictureSource(bare, DownloadPicture.Art))

        // No IMDb id and nothing else: nothing to fetch.
        val other = media(metaId = "kitsu:1").copy(poster = null)
        assertNull(downloadPictureSource(other, DownloadPicture.Poster))
        assertNull(downloadPictureSource(other, DownloadPicture.Art))
    }

    @Test
    fun onlyHttpsAddressesWithAHostAreFetched() {
        assertTrue(isPictureSourceUrl("https://a.test/x.jpg"))
        assertFalse(isPictureSourceUrl("http://a.test/x.jpg"))
        assertFalse(isPictureSourceUrl("https:///x.jpg"))
        assertFalse(isPictureSourceUrl("https://user@a.test/x.jpg"))
        assertFalse(isPictureSourceUrl("file:///x.jpg"))
        assertFalse(isPictureSourceUrl("https://a.test/" + "x".repeat(5000)))
    }

    @Test
    fun picturesAreToldFromOtherAnswersByTheirFirstBytes() {
        fun bytes(vararg values: Int) = ByteArray(values.size) { values[it].toByte() }
        assertTrue(looksLikePicture(bytes(0xFF, 0xD8, 0xFF, 0xE0)))
        assertTrue(looksLikePicture(bytes(0x89, 'P'.code, 'N'.code, 'G'.code, 0x0D)))
        assertTrue(looksLikePicture("RIFF0000WEBPVP8 ".encodeToByteArray()))
        assertTrue(looksLikePicture("GIF89a".encodeToByteArray()))
        assertFalse(looksLikePicture("<!doctype html>".encodeToByteArray()))
        assertFalse(looksLikePicture("{\"error\":1}".encodeToByteArray()))
        assertFalse(looksLikePicture(ByteArray(0)))
    }

    @Test
    fun aNotificationNamesAFilmByItsTitleAndAnEpisodeByItsShowAndName() {
        assertEquals("The Shawshank Redemption", downloadNotificationTitle(media()))
        val episode = media(metaId = "tt0903747", showTitle = "Breaking Bad", episodeTag = "S01E01")
        assertEquals("Breaking Bad · Pilot", downloadNotificationTitle(episode.copy(episodeName = "Pilot")))
        // No name of its own: its tag says which one.
        assertEquals("Breaking Bad · S01E01", downloadNotificationTitle(episode.copy(episodeName = " ")))
    }
}
