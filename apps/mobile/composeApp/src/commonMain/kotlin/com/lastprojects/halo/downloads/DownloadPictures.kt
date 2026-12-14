package com.lastprojects.halo.downloads

import io.ktor.client.HttpClient
import io.ktor.client.request.prepareGet
import io.ktor.client.statement.bodyAsChannel
import io.ktor.http.contentLength
import io.ktor.http.isSuccess
import io.ktor.utils.io.readAvailable
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.withTimeoutOrNull
import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable

/**
 * The pictures kept beside a finished video, so its card looks the same with
 * no network as with one: the title's poster (a phone's card) and its 16:9 art
 * (a tablet's card: the episode's still, else the title's backdrop). Fetched
 * once the video is whole, and asked for again at a later launch when they
 * could not be had. No logo: no download card draws one.
 */
@Serializable
internal enum class DownloadPicture(val suffix: String) {
    @SerialName("poster")
    Poster("poster"),

    @SerialName("art")
    Art("art"),
}

/** Beside the video, named after it. No extension: the image loader reads the format from the bytes. */
internal fun DownloadEntry.pictureFileName(picture: DownloadPicture): String = "$fileName.${picture.suffix}"

/** Every picture name this entry may own, saved or not: a removal deletes them all. */
internal val DownloadEntry.pictureFileNames: List<String>
    get() = DownloadPicture.entries.map(::pictureFileName)

/** Where [picture] comes from for [media], or null when there is no address it may be fetched from. */
internal fun downloadPictureSource(media: DownloadMedia, picture: DownloadPicture): String? {
    val candidates = when (picture) {
        DownloadPicture.Poster -> listOf(media.poster, metahubUrl("poster", media.metaId))
        DownloadPicture.Art -> listOf(media.episodeThumbnail, media.background, metahubUrl("background", media.metaId))
    }
    return candidates.firstOrNull { it != null && isPictureSourceUrl(it) }
}

/** The title's picture by its IMDb id, the way catalogs name them; null for any other id. */
private fun metahubUrl(kind: String, metaId: String): String? =
    if (ImdbId.matches(metaId)) "https://images.metahub.space/$kind/medium/$metaId/img" else null

private val ImdbId = Regex("^tt\\d{1,10}$")

/** Only an https address with a host, of a sane length. A picture is never fetched over plain http. */
internal fun isPictureSourceUrl(url: String): Boolean {
    if (url.length > 4096 || !url.startsWith("https://")) return false
    val host = url.removePrefix("https://").takeWhile { it != '/' && it != '?' && it != '#' }
    return host.isNotEmpty() && host.none { it.isWhitespace() || it == '@' }
}

/** Larger than any real poster or backdrop: anything bigger is refused. */
internal const val MaxPictureBytes = 10 * 1024 * 1024

/** Whether [bytes] start like a picture the image loader can draw: JPEG, PNG, WebP or GIF. */
internal fun looksLikePicture(bytes: ByteArray): Boolean {
    fun at(index: Int) = bytes.getOrNull(index)?.toInt()?.and(0xFF)
    fun ascii(from: Int, text: String) = text.indices.all { at(from + it) == text[it].code }
    return when {
        at(0) == 0xFF && at(1) == 0xD8 && at(2) == 0xFF -> true
        at(0) == 0x89 && ascii(1, "PNG") -> true
        ascii(0, "RIFF") && ascii(8, "WEBP") -> true
        ascii(0, "GIF8") -> true
        else -> false
    }
}

/** Fetches one picture's bytes, or null when there is none to be had now. */
internal fun interface DownloadPictureFetcher {
    suspend fun fetch(url: String): ByteArray?
}

/**
 * Over the network, refusing anything over [MaxPictureBytes] as soon as it is
 * known to be: by its declared length, or while reading. Failures are nulls;
 * the picture is asked for again at a later launch.
 */
internal class HttpDownloadPictureFetcher(private val http: HttpClient) : DownloadPictureFetcher {
    override suspend fun fetch(url: String): ByteArray? = try {
        withTimeoutOrNull(PictureTimeoutMillis) { read(url) }
    } catch (cancellation: CancellationException) {
        throw cancellation
    } catch (_: Throwable) {
        null
    }

    private suspend fun read(url: String): ByteArray? =
        http.prepareGet(url).execute { response ->
            if (!response.status.isSuccess()) return@execute null
            if ((response.contentLength() ?: 0) > MaxPictureBytes) return@execute null
            val channel = response.bodyAsChannel()
            val out = ByteArrayOutputBuffer()
            val chunk = ByteArray(64 * 1024)
            while (true) {
                val read = channel.readAvailable(chunk, 0, chunk.size)
                if (read == -1) break
                if (read == 0) {
                    if (channel.isClosedForRead) break
                    continue
                }
                if (out.size + read > MaxPictureBytes) return@execute null
                out.append(chunk, read)
            }
            out.toByteArray().takeIf { it.isNotEmpty() }
        }

    private companion object {
        const val PictureTimeoutMillis = 20_000L
    }
}

/** A growable byte buffer; common code has no ByteArrayOutputStream. */
private class ByteArrayOutputBuffer {
    private var bytes = ByteArray(64 * 1024)
    var size = 0
        private set

    fun append(chunk: ByteArray, count: Int) {
        if (size + count > bytes.size) bytes = bytes.copyOf(maxOf(bytes.size * 2, size + count))
        chunk.copyInto(bytes, size, 0, count)
        size += count
    }

    fun toByteArray(): ByteArray = bytes.copyOf(size)
}
