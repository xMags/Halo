package com.lastprojects.halo.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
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
import androidx.compose.ui.unit.Dp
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

/**
 * The counter of plays as one line, filled by the share of the plan's plays
 * that is left: amber when few are. One look for every plan, however many
 * plays it has. None for a count without a limit.
 */
@Composable
internal fun PlayMeterTrack(
    meter: PlayMeter,
    modifier: Modifier = Modifier.width(DefaultTrackWidth),
    lit: Color = HaloColors.AccentInk,
    spent: Color = HaloColors.wash(0.16f),
) {
    if (meter.limit == 0) return
    Box(modifier.height(TrackHeight).background(spent, TrackShape)) {
        if (meter.remaining == 0) return@Box
        val left = if (meter.tone == MeterTone.Low) HaloColors.Gold else lit
        val shareLeft = meter.remaining.toFloat() / meter.limit
        // Never shorter than a dot: one play of many still shows.
        Box(Modifier.widthIn(min = TrackHeight).fillMaxWidth(shareLeft).height(TrackHeight).background(left, TrackShape))
    }
}

/** The counter's words, amber when few plays are left. */
@Composable
internal fun PlayMeterText(meter: PlayMeter, ink: Color = HaloColors.Text) {
    Text(meter.text, color = if (meter.tone == MeterTone.Low) HaloColors.Gold else ink, fontSize = 14.sp)
}

/** The counter in one row: its line and its words. The line gives way on a narrow screen, so the words stay on one row. */
@Composable
internal fun PlayMeterLine(
    meter: PlayMeter,
    modifier: Modifier = Modifier,
    trackWidth: Dp = DefaultTrackWidth,
    ink: Color = HaloColors.Text,
    spent: Color = HaloColors.wash(0.16f),
) {
    Row(
        modifier,
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        PlayMeterTrack(meter, Modifier.weight(1f, fill = false).width(trackWidth), lit = ink, spent = spent)
        PlayMeterText(meter, ink)
    }
}

/** The counter across a whole row: its words at the far edge, and its line from the start up to them. */
@Composable
internal fun PlayMeterRow(meter: PlayMeter, modifier: Modifier = Modifier) {
    Row(
        modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        PlayMeterTrack(meter, Modifier.weight(1f), lit = HaloColors.Text)
        PlayMeterText(meter)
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
        allowance.meter?.let { PlayMeterTrack(it, Modifier.fillMaxWidth().padding(bottom = 18.dp), ink, spent) }
        Text(notice.title, color = ink, fontSize = 18.sp, fontWeight = FontWeight.SemiBold)
        if (notice.text.isNotEmpty()) {
            Text(notice.text, color = quietInk, fontSize = 14.sp, lineHeight = 20.sp, modifier = Modifier.padding(top = 6.dp))
        }
    }
}

private val DefaultTrackWidth = 120.dp
private val TrackHeight = 4.dp
private val TrackShape = RoundedCornerShape(TrackHeight / 2)
