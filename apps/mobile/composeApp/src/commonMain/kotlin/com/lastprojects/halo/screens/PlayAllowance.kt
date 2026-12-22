package com.lastprojects.halo.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.delay
import com.lastprojects.halo.SessionGraph
import com.lastprojects.halo.api.MeterTone
import com.lastprojects.halo.api.PlayMeter
import com.lastprojects.halo.api.PlaybackNotice
import com.lastprojects.halo.api.StreamsResult
import com.lastprojects.halo.browse.allowanceRefreshDelayMs
import com.lastprojects.halo.cache.QueryState
import com.lastprojects.halo.ui.HaloColors

/** What the account's plan says about one video, as its pages draw it. */
internal data class PlayAllowance(
    val meter: PlayMeter? = null,
    /** Why the server's own sources are left out now. */
    val notice: PlaybackNotice? = null,
    /** Nothing else has the video either, so there is nothing to browse. */
    val blocked: Boolean = false,
) {
    companion object {
        val None = PlayAllowance()
    }
}

/**
 * The plan's word on [videoId], kept up to date while a page shows it.
 * [streams] is the page's own query for the video: when the plan's answer has
 * changed since those sources were found, they are asked for again.
 */
@Composable
internal fun rememberPlayAllowance(
    graph: SessionGraph,
    type: String,
    videoId: String,
    streams: QueryState<StreamsResult>,
): PlayAllowance {
    val query by remember(graph, videoId) { graph.allowance.observe(videoId) }.collectAsState(QueryState())
    val answer = query.value
    val shownStreams by rememberUpdatedState(streams)

    LaunchedEffect(graph, videoId, answer?.refreshAtMs) {
        val refreshAt = answer?.refreshAtMs ?: return@LaunchedEffect
        while (true) {
            delay(allowanceRefreshDelayMs(refreshAt, graph.nowMs()))
            graph.allowance.refresh(videoId)
        }
    }
    LaunchedEffect(graph, type, videoId, answer, query.isFetching) {
        if (answer == null || query.isFetching || shownStreams.isFetching) return@LaunchedEffect
        val found = shownStreams.value ?: return@LaunchedEffect
        if ((answer.notice != null) != (found.notice != null)) graph.browse.retryStreams(type, videoId)
    }
    return remember(answer, streams.value) { playAllowanceOf(answer?.meter, answer?.notice, streams.value) }
}

/** The account's own answer words the time for this place, so its notice comes before the sources' one. */
internal fun playAllowanceOf(meter: PlayMeter?, notice: PlaybackNotice?, streams: StreamsResult?): PlayAllowance {
    val heldBack = streams?.notice ?: return PlayAllowance(meter)
    return PlayAllowance(
        meter = meter,
        notice = notice ?: heldBack,
        blocked = streams.results.none { it.streams.isNotEmpty() },
    )
}

/** The counter of plays as thin bars: one per play, the ones left lit, amber when few are. None for a count without bars. */
@Composable
internal fun PlayMeterBars(
    meter: PlayMeter,
    modifier: Modifier = Modifier,
    lit: Color = HaloColors.AccentInk,
    spent: Color = HaloColors.wash(0.16f),
) {
    if (meter.segments == 0) return
    Row(modifier, horizontalArrangement = Arrangement.spacedBy(BarGap)) {
        MeterBars(meter, lit, spent) { Modifier.width(22.dp) }
    }
}

/** The counter in one line: its bars and its words. */
@Composable
internal fun PlayMeterLine(
    meter: PlayMeter,
    modifier: Modifier = Modifier,
    ink: Color = HaloColors.Text,
    spent: Color = HaloColors.wash(0.16f),
) {
    Row(
        modifier,
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        PlayMeterBars(meter, lit = ink, spent = spent)
        Text(meter.text, color = if (meter.tone == MeterTone.Low) HaloColors.Gold else ink, fontSize = 14.sp)
    }
}

/** Why nothing plays now, in the server's words, where the sources would stand. */
@Composable
internal fun PlaysUsed(
    allowance: PlayAllowance,
    modifier: Modifier = Modifier,
    ink: Color = HaloColors.Text,
    quietInk: Color = HaloColors.TextDim,
    spent: Color = HaloColors.wash(0.16f),
) {
    val notice = allowance.notice ?: return
    Column(modifier) {
        allowance.meter?.takeIf { it.segments > 0 }?.let { meter ->
            Row(Modifier.fillMaxWidth().padding(bottom = 18.dp), horizontalArrangement = Arrangement.spacedBy(BarGap)) {
                MeterBars(meter, ink, spent) { Modifier.weight(1f) }
            }
        }
        Text(notice.title, color = ink, fontSize = 18.sp, fontWeight = FontWeight.SemiBold)
        if (notice.text.isNotEmpty()) {
            Text(notice.text, color = quietInk, fontSize = 14.sp, lineHeight = 20.sp, modifier = Modifier.padding(top = 6.dp))
        }
    }
}

@Composable
private fun RowScope.MeterBars(meter: PlayMeter, lit: Color, spent: Color, width: RowScope.() -> Modifier) {
    val left = if (meter.tone == MeterTone.Low) HaloColors.Gold else lit
    repeat(meter.segments) { index ->
        Box(width().height(4.dp).background(if (index < meter.remaining) left else spent, RoundedCornerShape(2.dp)))
    }
}

private val BarGap = 5.dp
