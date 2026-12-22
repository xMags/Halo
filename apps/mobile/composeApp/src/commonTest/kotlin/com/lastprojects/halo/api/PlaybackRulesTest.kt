package com.lastprojects.halo.api

import kotlinx.serialization.json.Json
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull

private const val PlayLinks = "https://halo.example/play/"

class PlaybackRulesTest {
    @Test
    fun readsTheCounterAndTheNotice() {
        val answer = readAllowance(
            Json.parseToJsonElement(
                """{"meter":{"text":"1 play left today","detail":"Back to 3 at midnight","segments":3,"remaining":1,"tone":"low"},
                "notice":{"kind":"plays","title":"No plays left today","text":"Back at midnight.","label":"Back at midnight","actions":[]},
                "refreshAt":1798050600000}""",
            ),
        )

        assertEquals(PlayMeter("1 play left today", "Back to 3 at midnight", 3, 1, MeterTone.Low), answer.meter)
        assertEquals(PlaybackNotice("plays", "No plays left today", "Back at midnight.", "Back at midnight"), answer.notice)
        assertEquals(1_798_050_600_000L, answer.refreshAtMs)
    }

    @Test
    fun aCounterIsKeptWithinWhatCanBeDrawn() {
        val meter = readAllowance(
            Json.parseToJsonElement("""{"meter":{"text":"Many","segments":500,"remaining":900,"tone":"sparkly"}}"""),
        ).meter

        assertEquals(PlayMeter("Many", segments = 10, remaining = 10, tone = MeterTone.Normal), meter)
    }

    @Test
    fun aButtonOfAnUnknownKindIsLeftOut() {
        val notice = readPlaybackNotice(
            Json.parseToJsonElement(
                """{"kind":"screens","title":"Playing on TV","actions":[{"kind":"upgrade","label":"Upgrade"},
                {"kind":"take_over","label":"Watch here instead","screenId":"s1"},{"kind":"take_over","label":"No screen"}]}""",
            ),
        )

        assertEquals(listOf(TakeOver("Watch here instead", "s1")), notice?.takeOvers)
        assertEquals("Playing on TV", notice?.label)
    }

    @Test
    fun aRefusalWithoutWordsHoldsNothingBack() {
        assertNull(readPlaybackVerdict(Json.parseToJsonElement("""{"allowed":false}""")).refusal)
        assertNull(readPlaybackVerdict(Json.parseToJsonElement("""{"allowed":true,"notice":{"title":"Hello"}}""")).refusal)
    }

    @Test
    fun reportsAreNeitherConstantNorNever() {
        fun every(seconds: String) =
            readPlaybackVerdict(Json.parseToJsonElement("""{"allowed":true,"reportEverySeconds":$seconds}""")).reportEverySeconds

        assertEquals(5, every("0"))
        assertEquals(30, every("30"))
        assertEquals(600, every("1e12"))
        assertNull(every("null"))
    }

    @Test
    fun aMalformedNoticeDoesNotLoseTheSources() {
        val answer = HaloJson.decodeFromString(StreamsResult.serializer(), """{"results":[],"errors":[],"notice":"soon"}""")
        assertNull(answer.notice)

        val held = HaloJson.decodeFromString(StreamsResult.serializer(), """{"results":[],"notice":{"title":"No plays left"}}""")
        assertEquals("No plays left", held.notice?.title)
    }

    @Test
    fun onlyTheServersOwnLinksAreMarkedAsDownloads() {
        assertEquals("${PlayLinks}abc?for=download", downloadLink("${PlayLinks}abc", PlayLinks))
        assertEquals("${PlayLinks}abc?x=1&for=download", downloadLink("${PlayLinks}abc?x=1", PlayLinks))
        assertEquals("https://cdn.example/a.mkv", downloadLink("https://cdn.example/a.mkv", PlayLinks))
        assertEquals("${PlayLinks}abc", downloadLink("${PlayLinks}abc", null))
    }
}
