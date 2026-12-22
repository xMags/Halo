package com.lastprojects.halo.player

import android.net.Uri
import androidx.annotation.OptIn
import androidx.media3.common.C
import androidx.media3.common.util.UnstableApi
import androidx.media3.extractor.DefaultExtractorsFactory
import androidx.media3.extractor.Extractor
import androidx.media3.extractor.ExtractorsFactory
import androidx.media3.extractor.mkv.MatroskaExtractor
import androidx.media3.extractor.text.DefaultSubtitleParserFactory
import androidx.media3.extractor.text.SubtitleParser

/*
 * A Matroska file states its video's frame rate in its header, as the time
 * each frame lasts (`DefaultDuration`). Media3 reads that value but does not
 * pass it on as the track's frame rate, so the player measured it from the
 * first five seconds of frames and the TV switched its display mode after the
 * film had started: a blackout, and on some devices the HDMI sound dropped
 * with it. Read here as the header is parsed, before a frame is decoded.
 */

/** Matroska's `TrackEntry` element. */
private const val TrackEntryId = 0xAE

/** The frame rate a frame lasting [durationNs] gives, snapped to a standard rate; null for none. */
internal fun frameRateOfDuration(durationNs: Long): Double? {
    if (durationNs <= 0) return null
    return Media3Mapping.snapFrameRate(1_000_000_000.0 / durationNs)
}

/** Media3's Matroska reader, reporting the first video track's stated frame rate through [onRate]. */
@OptIn(UnstableApi::class)
private class FrameRateMatroskaExtractor(
    subtitleParserFactory: SubtitleParser.Factory,
    flags: Int,
    private val onRate: (Double) -> Unit,
) : MatroskaExtractor(subtitleParserFactory, flags) {
    private var reported = false

    override fun endMasterElement(id: Int) {
        if (id == TrackEntryId && !reported) {
            val track = runCatching { getCurrentTrack(id) }.getOrNull()
            // Media3 stores its own track type here, not Matroska's number (video 1, sound 2).
            if (track != null && track.type == C.TRACK_TYPE_VIDEO) {
                frameRateOfDuration(track.defaultSampleDurationNs.toLong())?.let { rate ->
                    reported = true
                    onRate(rate)
                }
            }
        }
        super.endMasterElement(id)
    }
}

/**
 * Media3's own extractors, with its Matroska reader replaced by one that
 * reports the stated frame rate ([onRate], on the loading thread). Every
 * setting the media source factory passes on reaches both, so subtitles are
 * parsed as before.
 */
@OptIn(UnstableApi::class)
internal class FrameRateExtractorsFactory(private val onRate: (Double) -> Unit) : ExtractorsFactory {
    private val delegate = DefaultExtractorsFactory()
    private var subtitleParserFactory: SubtitleParser.Factory = DefaultSubtitleParserFactory()
    private var transcodeText = true

    override fun experimentalSetTextTrackTranscodingEnabled(textTrackTranscodingEnabled: Boolean): ExtractorsFactory {
        transcodeText = textTrackTranscodingEnabled
        delegate.experimentalSetTextTrackTranscodingEnabled(textTrackTranscodingEnabled)
        return this
    }

    override fun setSubtitleParserFactory(subtitleParserFactory: SubtitleParser.Factory): ExtractorsFactory {
        this.subtitleParserFactory = subtitleParserFactory
        delegate.setSubtitleParserFactory(subtitleParserFactory)
        return this
    }

    override fun experimentalSetCodecsToParseWithinGopSampleDependencies(codecsToParseWithinGopSampleDependencies: Int): ExtractorsFactory {
        delegate.experimentalSetCodecsToParseWithinGopSampleDependencies(codecsToParseWithinGopSampleDependencies)
        return this
    }

    override fun setParseHagcMetadata(parseHagcMetadata: Boolean): ExtractorsFactory {
        delegate.setParseHagcMetadata(parseHagcMetadata)
        return this
    }

    override fun createExtractors(): Array<Extractor> = withRateReader(delegate.createExtractors())

    override fun createExtractors(uri: Uri, responseHeaders: Map<String, List<String>>): Array<Extractor> =
        withRateReader(delegate.createExtractors(uri, responseHeaders))

    private fun withRateReader(extractors: Array<Extractor>): Array<Extractor> = Array(extractors.size) { index ->
        val extractor = extractors[index]
        if (extractor !is MatroskaExtractor) return@Array extractor
        // The flags the default factory gives its own reader.
        val flags = if (transcodeText) 0 else MatroskaExtractor.FLAG_EMIT_RAW_SUBTITLE_DATA
        FrameRateMatroskaExtractor(subtitleParserFactory, flags, onRate)
    }
}
