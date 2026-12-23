package com.lastprojects.halo.screens.player

import com.lastprojects.halo.browse.followingEpisodeTag
import com.lastprojects.halo.downloads.DeviceDownloadRuntime
import com.lastprojects.halo.downloads.DownloadStatus
import com.lastprojects.halo.shell.playbackContext
import com.lastprojects.halo.shell.playerRoute
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.map

/** The finished download of [videoId], ready to play; null when there is none. */
internal fun DeviceDownloadRuntime.savedPlayback(videoId: String): PlaybackContext? {
    val entry = entryFor(videoId) ?: return null
    val files = playbackFiles(entry) ?: return null
    return entry.playerRoute(files).playbackContext()
}

/** The videos with a finished download. A download still moving changes nothing here. */
internal fun DeviceDownloadRuntime.savedVideoIds(): Flow<Set<String>> = entries
    .map { all -> all.filter { it.status == DownloadStatus.Done }.map { it.videoId }.toSet() }
    .distinctUntilChanged()

/**
 * The finished download of the episode numbered right after [current], for
 * when nothing can be asked what follows. Only the very next number counts:
 * skipping over an episode that was never saved would spoil it.
 */
internal fun DeviceDownloadRuntime.savedPlaybackAfter(current: PlaybackContext): PlaybackContext? {
    val followingTag = current.episodeTag?.let(::followingEpisodeTag) ?: return null
    val following = entries.value.firstOrNull { entry ->
        entry.media.itemId == current.itemId && entry.media.episodeTag == followingTag
    } ?: return null
    return savedPlayback(following.videoId)
}
