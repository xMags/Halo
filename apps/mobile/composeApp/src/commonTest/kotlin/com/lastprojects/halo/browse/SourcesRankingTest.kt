package com.lastprojects.halo.browse

import kotlinx.serialization.json.JsonElement
import com.lastprojects.halo.api.AddonSource
import com.lastprojects.halo.api.AddonStreams
import com.lastprojects.halo.api.HaloJson
import com.lastprojects.halo.api.Stream
import com.lastprojects.halo.api.StreamBehaviorHints
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull

/**
 * How the sources page takes its order: always from the rule run here, so it
 * never depends on which rule a server runs. Mirrors the desktop's sources
 * model.
 */
class SourcesRankingTest {
    private val gb = 1_000_000_000L

    private fun halo(rank: Int, fit: String): JsonElement =
        HaloJson.parseToJsonElement("""{"rank":$rank,"fit":"$fit"}""")

    private fun stream(id: String, title: String, sizeBytes: Long, halo: JsonElement? = null) = Stream(
        url = "https://cdn.test/$id",
        title = title,
        behaviorHints = StreamBehaviorHints(videoSize = sizeBytes),
        halo = halo,
    )

    /** An hour on a 20 Mbps line: a budget of 14 Mbps. */
    private val runtime = 3600.0
    private val device = RankingDevice(lineMbps = 20.0)

    /**
     * The 1080p (9 GB, 20 Mbps) is over budget; the 2160p (4.5 GB, 10 Mbps)
     * and the 720p (2 GB) fit. So the order is 2160p, 720p, 1080p.
     */
    private fun groups(
        fhdHalo: JsonElement? = null,
        uhdHalo: JsonElement? = null,
        hdHalo: JsonElement? = null,
    ) = listOf(
        AddonStreams(
            AddonSource("a", "Addon A"),
            listOf(
                stream("fhd", "Film.1080p.x264 [RD+]", 9 * gb, fhdHalo),
                stream("uhd", "Film.2160p.HEVC [RD+]", 9 * gb / 2, uhdHalo),
            ),
        ),
        AddonStreams(AddonSource("b", "Addon B"), listOf(stream("hd", "Film.720p.x264 [RD+]", 2 * gb, hdHalo))),
    )

    private fun order(resolve: SourcesResolve) = resolve.pool.map { it.stream.url!!.removePrefix("https://cdn.test/") }

    private fun fits(resolve: SourcesResolve) = resolve.pool.associate { it.stream.url!!.removePrefix("https://cdn.test/") to it.fit }

    private val localOrder = listOf("uhd", "hd", "fhd")
    private val localFits = mapOf("uhd" to SourceFit.Fits, "hd" to SourceFit.Fits, "fhd" to SourceFit.OverBudget)

    @Test
    fun theRuleRunsHere() {
        val resolve = resolveSources(groups(), emptyList(), runtime, device = device)
        assertEquals(localOrder, order(resolve))
        assertEquals(listOf(0, 1, 2), resolve.pool.map { it.rank })
        assertEquals(localFits, fits(resolve))
        assertEquals(20.0, resolve.pool.single { it.key == "a:0" }.neededMbps, 1e-9)
    }

    @Test
    fun aServersOwnAnnotationsAreNotUsed() {
        // An older server's order put the 1080p first and called the 2160p too large for the screen.
        val served = groups(
            fhdHalo = halo(0, "fits"),
            uhdHalo = halo(4, "exceedsScreen"),
            hdHalo = halo(9, "overBudget"),
        )
        val resolve = resolveSources(served, emptyList(), runtime, device = device)
        assertEquals(localOrder, order(resolve))
        assertEquals(localFits, fits(resolve))
    }

    @Test
    fun theTvDecoderFilterRunsFirstAndRanksStayDense() {
        val uhd10 = HardwareVideoDecoder(maxWidth = 3840, maxHeight = 2160, tenBit = true)
        val noAv1 = VideoDecoderSupport(mapOf(VideoCodecFamily.H264 to uhd10, VideoCodecFamily.Hevc to uhd10))
        val answer = listOf(
            AddonStreams(
                AddonSource("a", "Addon A"),
                listOf(
                    stream("av1", "Film.2160p.AV1 [RD+]", 3 * gb),
                    stream("hevc", "Film.2160p.HEVC [RD+]", 4 * gb),
                    stream("avc", "Film.1080p.x264 [RD+]", 3 * gb),
                ),
            ),
        )
        val resolve = resolveSources(answer, emptyList(), runtime, noAv1, device)
        assertEquals(1, resolve.unplayableCount)
        // The dropped source never takes a place.
        assertEquals(listOf("hevc", "avc"), order(resolve))
        assertEquals(listOf(0, 1), resolve.pool.map { it.rank })
    }

    @Test
    fun onlyAnOverBudgetSourceCarriesTheWarning() {
        val resolve = resolveSources(groups(), emptyList(), runtime, device = device)
        val warnings = resolve.pool.associate { it.key to sourceWarning(it) }
        assertEquals("May buffer on this connection", warnings["a:0"])
        assertNull(warnings["a:1"])
        assertNull(warnings["b:0"])
    }

    @Test
    fun whenNothingFitsThePickItselfCarriesTheWarning() {
        val slow = RankingDevice(lineMbps = 2.0)
        val resolve = resolveSources(groups(), emptyList(), runtime, device = slow)
        val listing = buildListing(resolve, SourceFilter.All, SourceSort.Recommended, revealAll = false)
        // The lightest file leads when every one is over budget.
        assertEquals("b:0", listing.pick?.key)
        assertEquals(MayBufferWarning, listing.pick?.let(::sourceWarning))
        // Nothing is hidden because of its fit.
        assertEquals(3, resolve.pool.size)
    }
}
