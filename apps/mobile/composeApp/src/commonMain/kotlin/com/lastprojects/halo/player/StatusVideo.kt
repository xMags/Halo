package com.lastprojects.halo.player

import io.ktor.client.HttpClient
import io.ktor.client.request.header
import io.ktor.client.request.prepareGet
import io.ktor.http.HttpHeaders
import io.ktor.http.Url
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.withTimeoutOrNull

/*
 * Status videos: when a debrid add-on cannot hand over the real file (the
 * torrent is not cached yet, the download failed, the account hit a limit),
 * it answers the play link with a short clip that says so instead of an
 * error. The player would play that clip as if it were the title. These are
 * recognised here so the player can say it itself.
 *
 * The rule is `@halo/core`'s `statusVideo.ts` and the desktop's
 * `core/rules/StatusVideo`, held to the same vectors
 * (`packages/core/test/vectors/status-video.json`).
 */

/** What the clip is about, as far as its link tells. */
internal enum class StatusVideoKind { Downloading, Failed, Limit, Unknown }

/** Where a play link ended up after its redirects, and what the answer said about the file. */
internal data class PlaybackAnswer(
    /** The final URL, after redirects. */
    val url: String,
    val contentType: String?,
    /** The whole file's size in bytes, when the answer told it. */
    val totalBytes: Long?,
)

/** No real title is this small; status clips are a few hundred kilobytes to a few megabytes. */
internal const val StatusVideoMaxBytes = 8L * 1024 * 1024

private const val ElfHostedSlateHost = "slate.elfhosted.com"
private val VideosFolderStatus = Regex("^(downloading|download_failed|failed_[a-z_]+|limits_exceeded|blocked_access)_v\\d+\\.mp4$")
private val ExceptionsFolderStatus = Regex("^([a-z0-9_-]+)\\.mp4$")
private val ExceptionsFolderDownloading = setOf("torrent_downloading", "torrent_not_downloaded")
private val ExceptionsFolderLimits = setOf(
    "daily_download_limit",
    "exceed_remote_traffic_limit",
    "queue_full",
    "too_many_requests",
    "torrent_limit",
)

/** Playlists are tiny text files whatever they stream, so size says nothing about them. */
private val PlaylistType = Regex("mpegurl|dash\\+xml", RegexOption.IGNORE_CASE)

/** An absolute http(s) address, or null for anything that does not parse as one. */
private fun parsedUrl(raw: String): Url? {
    val scheme = raw.substringBefore("://", "").lowercase()
    if (scheme != "http" && scheme != "https") return null
    return try {
        Url(raw).takeIf { it.host.isNotEmpty() }
    } catch (_: Throwable) {
        null
    }
}

/**
 * The status clip this answer is, or null when it looks like the title itself.
 * [bySize] also treats any small video file as one: right for an add-on's
 * stream, wrong for a pasted link, which may really be a short clip.
 * [declaredBytes] is the file size the add-on declared for the stream
 * (`behaviorHints.videoSize`): an answer of exactly that size is the file it
 * promised, however small, because a status clip never matches the size of
 * the file it stands in for.
 */
internal fun statusVideoKind(answer: PlaybackAnswer, bySize: Boolean, declaredBytes: Long? = null): StatusVideoKind? {
    val url = parsedUrl(answer.url) ?: return null
    if (url.host.lowercase() == ElfHostedSlateHost) return StatusVideoKind.Unknown

    val segments = url.encodedPath.split('/').filter { it.isNotEmpty() }
    val file = segments.getOrNull(segments.size - 1)?.lowercase().orEmpty()
    val folder = segments.getOrNull(segments.size - 2)?.lowercase().orEmpty()

    if (folder == "videos") {
        VideosFolderStatus.find(file)?.let { match ->
            return when (match.groupValues[1]) {
                "downloading" -> StatusVideoKind.Downloading
                "limits_exceeded" -> StatusVideoKind.Limit
                else -> StatusVideoKind.Failed
            }
        }
    }
    if (folder == "exceptions" && segments.getOrNull(segments.size - 3)?.lowercase() == "static") {
        ExceptionsFolderStatus.find(file)?.let { match ->
            return when (match.groupValues[1]) {
                in ExceptionsFolderDownloading -> StatusVideoKind.Downloading
                in ExceptionsFolderLimits -> StatusVideoKind.Limit
                else -> StatusVideoKind.Failed
            }
        }
    }

    if (!bySize) return null
    val type = answer.contentType?.lowercase().orEmpty()
    val total = answer.totalBytes
    if (type.startsWith("video/") && !PlaylistType.containsMatchIn(type) && total != null && total in 1 until StatusVideoMaxBytes && total != declaredBytes) {
        return StatusVideoKind.Unknown
    }
    return null
}

private val Digits = Regex("^\\d+$")

/** The file's full size from a ranged answer's Content-Range, or a whole answer's Content-Length. */
internal fun totalBytesOf(status: Int, contentRange: String?, contentLength: String?): Long? = when (status) {
    206 -> contentRange?.substringAfter('/', "")?.trim()?.takeIf { Digits.matches(it) }?.toLongOrNull()
    200 -> contentLength?.trim()?.takeIf { Digits.matches(it) }?.toLongOrNull()
    else -> null
}

/** What the player says in place of a status clip. */
internal data class StatusVideoCopy(val title: String, val text: String)

internal fun statusVideoCopy(kind: StatusVideoKind): StatusVideoCopy = when (kind) {
    StatusVideoKind.Downloading -> StatusVideoCopy(
        "Not ready yet",
        "Your debrid service is still downloading this source, and it can't tell how far along it is. " +
            "Try again in a few minutes, or pick another source.",
    )
    StatusVideoKind.Failed -> StatusVideoCopy(
        "This source didn't work",
        "Your debrid service couldn't get this file. Pick another source.",
    )
    StatusVideoKind.Limit -> StatusVideoCopy(
        "Debrid limit reached",
        "Your debrid service has reached a download or usage limit. Try again later, or pick another source.",
    )
    StatusVideoKind.Unknown -> StatusVideoCopy(
        "Not ready to play",
        "Your debrid service doesn't have this file ready. It may still be downloading. " +
            "Try again in a few minutes, or pick another source.",
    )
}

/** How long the player waits on the probe before opening the link anyway, as on the desktop. */
internal const val StatusProbeTimeoutMillis = 8_000L

/**
 * Asks a play link for its first byte, following redirects, and says whether
 * the answer is a status clip. A ranged GET, not a HEAD: ElfHosted answers
 * HEAD on a good link with its slate, so a HEAD would condemn sources that
 * play. Only the headers are read, never the body, because some hosts ignore
 * Range and start sending the whole file.
 *
 * Fails open: a timeout, a network error or an error status says null, and
 * the player opens the link and reports whatever goes wrong itself.
 */
internal class StatusVideoProbe(private val http: HttpClient) {
    suspend fun kindOf(
        playUrl: String,
        headers: Map<String, String>,
        bySize: Boolean,
        declaredBytes: Long? = null,
        timeoutMillis: Long = StatusProbeTimeoutMillis,
    ): StatusVideoKind? = try {
        withTimeoutOrNull(timeoutMillis) {
            http.prepareGet(playUrl) {
                // The source's own headers first, so the Range set after is the one sent.
                playbackHeaders(headers).forEach { (name, value) -> header(name, value) }
                header(HttpHeaders.Range, "bytes=0-0")
            }.execute { answer ->
                val status = answer.status.value
                if (status != 200 && status != 206) return@execute null
                statusVideoKind(
                    PlaybackAnswer(
                        url = answer.call.request.url.toString(),
                        contentType = answer.headers[HttpHeaders.ContentType],
                        totalBytes = totalBytesOf(
                            status,
                            answer.headers[HttpHeaders.ContentRange],
                            answer.headers[HttpHeaders.ContentLength],
                        ),
                    ),
                    bySize,
                    declaredBytes,
                )
            }
        }
    } catch (cancellation: CancellationException) {
        // withTimeoutOrNull turns its own timeout into null; this is the caller going away.
        throw cancellation
    } catch (_: Throwable) {
        null
    }
}
