package com.lastprojects.halo.api

import kotlinx.serialization.ExperimentalSerializationApi
import kotlinx.serialization.KSerializer
import kotlinx.serialization.builtins.nullable
import kotlinx.serialization.descriptors.SerialDescriptor
import kotlinx.serialization.encoding.Decoder
import kotlinx.serialization.encoding.Encoder
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonDecoder
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.booleanOrNull
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.doubleOrNull
import kotlinx.serialization.json.put

/*
 * What a server says about playing through its own sources (`playbackRules` in
 * `/capabilities`). The server words everything and decides everything; the
 * app draws it, so a rule can change there without an app update.
 */

enum class MeterTone { Normal, Low, Empty }

/** The counter to show, such as "2 plays left today". */
data class PlayMeter(
    val text: String,
    /** A second line, such as when the counter starts again. */
    val detail: String = "",
    /** Drawn as this many bars with [remaining] of them lit; no bars at 0. */
    val segments: Int = 0,
    val remaining: Int = 0,
    val tone: MeterTone = MeterTone.Normal,
)

/** A button on a notice that stops another screen and plays here instead. */
data class TakeOver(val label: String, val screenId: String)

/** Why something may not play now. */
data class PlaybackNotice(
    /** `plays` or `screens`. */
    val kind: String,
    val title: String,
    val text: String,
    /** For the button that stands where Play was, such as "Back at midnight". */
    val label: String,
    val takeOvers: List<TakeOver> = emptyList(),
)

/** The answer of `GET /allowance`. */
data class Allowance(
    val meter: PlayMeter? = null,
    /** Set when the title asked about cannot be played now. */
    val notice: PlaybackNotice? = null,
    /** When the counter next changes by itself. */
    val refreshAtMs: Long? = null,
) {
    companion object {
        val None = Allowance()
    }
}

enum class PlaybackReportState(val wire: String) {
    Start("start"),
    Playing("playing"),
    Paused("paused"),
    Stopped("stopped"),
}

/** What `POST /playback` is told: the link about to open, or playing. */
data class PlaybackReport(
    val link: String,
    val state: PlaybackReportState,
    /** This device's name, shown on the account's other screens. */
    val device: String,
    /** The screen to stop so this one can play. */
    val takeOver: String? = null,
    val positionSeconds: Double = 0.0,
)

data class PlaybackVerdict(
    /** Why it may not play; null when it may. */
    val refusal: PlaybackNotice? = null,
    /** How often to report while playing; null when the server does not need to know. */
    val reportEverySeconds: Int? = null,
)

/** Whether [url] is one of the links the server itself plays through. An addon's own link and a saved file are not. */
fun isServerPlayLink(url: String, playLinks: String?): Boolean =
    !playLinks.isNullOrEmpty() && url.startsWith(playLinks)

/** [url] marked as a download, which takes no screen; any other link as it is. */
fun downloadLink(url: String, playLinks: String?): String {
    if (!isServerPlayLink(url, playLinks)) return url
    val separator = if ('?' in url) '&' else '?'
    return "$url${separator}for=download"
}

/** Null when [value] is not a notice with a title. Buttons of a kind this app does not know are left out. */
fun readPlaybackNotice(value: JsonElement?): PlaybackNotice? {
    val notice = value as? JsonObject ?: return null
    val title = notice.text("title").ifEmpty { return null }
    return PlaybackNotice(
        kind = notice.text("kind"),
        title = title,
        text = notice.text("text"),
        label = notice.text("label").ifEmpty { title },
        takeOvers = (notice["actions"] as? JsonArray).orEmpty().mapNotNull(::readTakeOver),
    )
}

internal fun readAllowance(value: JsonElement): Allowance {
    val answer = value as? JsonObject ?: return Allowance.None
    return Allowance(
        meter = readMeter(answer["meter"]),
        notice = readPlaybackNotice(answer["notice"]),
        refreshAtMs = answer.number("refreshAt")?.toLong(),
    )
}

internal fun readPlaybackVerdict(value: JsonElement): PlaybackVerdict {
    val answer = value as? JsonObject ?: return PlaybackVerdict()
    val refused = (answer["allowed"] as? JsonPrimitive)?.booleanOrNull == false
    return PlaybackVerdict(
        // Refused only with a reason to show: a card without words helps nobody.
        refusal = if (refused) readPlaybackNotice(answer["notice"]) else null,
        reportEverySeconds = answer.number("reportEverySeconds")?.toInt()?.coerceIn(MinReportSeconds, MaxReportSeconds),
    )
}

internal fun playbackReportBody(report: PlaybackReport): JsonObject = buildJsonObject {
    put("link", report.link)
    put("state", report.state.wire)
    if (report.device.isNotEmpty()) put("device", report.device)
    report.takeOver?.let { put("takeOver", it) }
    if (report.positionSeconds > 0.0) put("positionSec", report.positionSeconds)
}

/** Reads a notice inside a decoded answer as leniently as [readPlaybackNotice]: a malformed one is none, not a failure. */
object PlaybackNoticeSerializer : KSerializer<PlaybackNotice?> {
    @OptIn(ExperimentalSerializationApi::class)
    override val descriptor: SerialDescriptor = JsonElement.serializer().nullable.descriptor

    override fun deserialize(decoder: Decoder): PlaybackNotice? =
        readPlaybackNotice((decoder as JsonDecoder).decodeJsonElement())

    /** A notice only ever comes from the server. */
    @OptIn(ExperimentalSerializationApi::class)
    override fun serialize(encoder: Encoder, value: PlaybackNotice?) = encoder.encodeNull()
}

private fun readMeter(value: JsonElement?): PlayMeter? {
    val meter = value as? JsonObject ?: return null
    val text = meter.text("text").ifEmpty { return null }
    val segments = meter.smallCount("segments")
    return PlayMeter(
        text = text,
        detail = meter.text("detail"),
        segments = segments,
        remaining = meter.smallCount("remaining").coerceAtMost(segments),
        tone = when (meter.text("tone")) {
            "low" -> MeterTone.Low
            "empty" -> MeterTone.Empty
            else -> MeterTone.Normal
        },
    )
}

private fun readTakeOver(value: JsonElement): TakeOver? {
    val action = value as? JsonObject ?: return null
    val takeOver = TakeOver(action.text("label"), action.text("screenId"))
    val usable = action.text("kind") == "take_over" && takeOver.label.isNotEmpty() && takeOver.screenId.isNotEmpty()
    return takeOver.takeIf { usable }
}

private fun JsonObject.text(name: String): String =
    (this[name] as? JsonPrimitive)?.takeIf { it.isString }?.content.orEmpty()

private fun JsonObject.number(name: String): Double? =
    (this[name] as? JsonPrimitive)?.takeUnless { it.isString }?.doubleOrNull?.takeIf { it.isFinite() }

private fun JsonObject.smallCount(name: String): Int = number(name)?.toInt()?.coerceIn(0, MaxSegments) ?: 0

/** The most bars that still read as a count at a glance. */
private const val MaxSegments = 10

/** Reports more often than this would be a mistake; rarer ones are useless. */
private const val MinReportSeconds = 5
private const val MaxReportSeconds = 600
