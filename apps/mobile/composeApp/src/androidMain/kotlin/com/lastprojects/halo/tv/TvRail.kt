package com.lastprojects.halo.tv

import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.CubicBezierEasing
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.tween
import androidx.compose.foundation.background
import androidx.compose.foundation.focusGroup
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusDirection
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusProperties
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.lastprojects.halo.SessionGraph
import com.lastprojects.halo.screens.AccountAvatar
import com.lastprojects.halo.tv.kit.TvAction
import com.lastprojects.halo.tv.kit.TvHaloMark
import com.lastprojects.halo.tv.kit.TvKeyMap
import com.lastprojects.halo.tv.kit.TvMetrics
import com.lastprojects.halo.tv.kit.TvSurface
import com.lastprojects.halo.tv.kit.TvSurfaceColors
import com.lastprojects.halo.ui.HaloColors
import kotlin.math.abs
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.launch

// The desktop rail's measures (apps/desktop/ui/shell/NavRail.qml), in dp,
// except the rows' pitch and tile: five rows at the desktop's 80 would run into
// the account picture on a 540 dp tall screen.
/** The rows' spacing, centre to centre. */
private val SectionPitch = 72.dp

/** A row's tile, which also holds the caption, centred in its row. */
private val TileHeight = 64.dp

/** The rail's content column is inset this far on each side. */
private val ColumnInset = 4.dp

private val IconSize = 28.8.dp

/** The current page's soft circle behind its icon. */
private val HaloSize = 52.dp

/** The circle while its row is focused: small enough to share the tile with the caption. */
private val FocusedHaloSize = 40.dp

/** How far a focused row's icon, and its circle, rise to make room for the caption. */
private const val CaptionLiftDp = 8f

// The circle's travel, the desktop's curves: the edge on the new row's side
// runs ahead, accelerating, then the trailing edge catches up, decelerating.
private val HaloStretch = CubicBezierEasing(0.5f, 0f, 0.9f, 0.5f)
private val HaloSnap = CubicBezierEasing(0.1f, 0.6f, 0.3f, 1f)
private const val HaloStretchMs = 110
private const val HaloSnapMs = 170

/** Qt's OutCubic, the caption's reveal. */
private val OutCubic = CubicBezierEasing(0.33f, 1f, 0.68f, 1f)
private const val CaptionRevealMs = 150

/**
 * The left rail, the desktop's: a solid strip of icons against the screen's
 * left edge that never widens. The current page is its outline in the accent
 * on one soft circle, which travels between rows (stretching from the old row
 * over the new, then letting go of the old) while the new page's icon plays
 * its motion. A focused row lifts its icon and names itself underneath.
 * Focus entering the rail lands on the current destination, not on whichever
 * icon happens to be level with where it came from.
 */
@Composable
internal fun TvRail(
    graph: SessionGraph,
    isCurrent: (TvRailItem) -> Boolean,
    onSelect: (TvRailItem) -> Unit,
    onAccount: () -> Unit,
    /** Left into the rail; called while the screen control still has focus. */
    onEnterFromScreen: () -> Unit,
    onFocusChange: (Boolean) -> Unit,
    /**
     * Right from the rail, or focus arriving there any way but Left: back to
     * the screen, which a plain focus search would not always find.
     */
    onLeave: () -> Unit,
) {
    val requesters = remember { TvRailItems.associateWith { FocusRequester() } }
    val current = TvRailItems.firstOrNull(isCurrent)
    val litIndex = current?.let { TvRailItems.indexOf(it) } ?: -1
    // Read when focus arrives, not when the rule was set up: by then the
    // current destination may have changed.
    val currentRequester by rememberUpdatedState(current?.let { requesters[it] })

    // The circle's edges in the rows' column, in dp, apart from the lift.
    val haloTop = remember { Animatable(0f) }
    val haloBottom = remember { Animatable(0f) }
    var haloPlaced by remember { mutableStateOf(false) }
    var focusedIndex by remember { mutableIntStateOf(-1) }
    // 0 to 1: how far the circle has made room for the lit row's caption. Its
    // own animation, so it eases too when a focused row becomes the lit one.
    val litReveal by animateFloatAsState(
        if (litIndex >= 0 && focusedIndex == litIndex) 1f else 0f,
        tween(CaptionRevealMs, easing = OutCubic),
        label = "tv-rail-circle",
    )
    val motionTimes = remember { TvRailItems.associateWith { Animatable(0f) } }
    val motionScope = rememberCoroutineScope()

    // Placed at once the first time, slid there after, from wherever it is: a
    // slide caught midway carries on from where it was.
    LaunchedEffect(litIndex) {
        if (litIndex < 0) {
            haloPlaced = false
            return@LaunchedEffect
        }
        val centre = SectionPitch.value * litIndex + SectionPitch.value / 2f
        val top = centre - HaloSize.value / 2f
        val bottom = centre + HaloSize.value / 2f
        if (!haloPlaced) {
            haloTop.snapTo(top)
            haloBottom.snapTo(bottom)
            haloPlaced = true
            return@LaunchedEffect
        }
        if (abs(top - haloTop.value) < 0.5f && abs(bottom - haloBottom.value) < 0.5f) return@LaunchedEffect
        val item = TvRailItems[litIndex]
        item.motion?.let { motion ->
            val time = motionTimes.getValue(item)
            motionScope.launch {
                time.snapTo(0f)
                time.animateTo(motion.durationMs.toFloat(), tween(motion.durationMs, easing = LinearEasing))
                time.snapTo(0f)
            }
        }
        val spanTop = minOf(haloTop.value, top)
        val spanBottom = maxOf(haloBottom.value, bottom)
        coroutineScope {
            launch { haloTop.animateTo(spanTop, tween(HaloStretchMs, easing = HaloStretch)) }
            launch { haloBottom.animateTo(spanBottom, tween(HaloStretchMs, easing = HaloStretch)) }
        }
        coroutineScope {
            launch { haloTop.animateTo(top, tween(HaloSnapMs, easing = HaloSnap)) }
            launch { haloBottom.animateTo(bottom, tween(HaloSnapMs, easing = HaloSnap)) }
        }
    }

    Box(
        Modifier
            .fillMaxHeight()
            .width(TvMetrics.RailWidth)
            // Solid: rows scroll under the rail, and a poster must not show
            // through it.
            .background(HaloColors.Background),
    ) {
        Box(
            Modifier
                .align(Alignment.CenterEnd)
                .fillMaxHeight()
                .width(1.dp)
                .background(HaloColors.Hairline),
        )
        Column(
            Modifier
                .fillMaxHeight()
                .padding(horizontal = ColumnInset)
                .padding(top = TvMetrics.VerticalMargin + 4.dp, bottom = TvMetrics.VerticalMargin)
                .onFocusChanged { onFocusChange(it.hasFocus) }
                .onPreviewKeyEvent { event ->
                    val right = TvKeyMap.actionFor(event.nativeKeyEvent.keyCode) == TvAction.Right
                    if (right && event.type == KeyEventType.KeyDown) onLeave()
                    right
                }
                .focusProperties {
                    onEnter = {
                        // A remote enters the rail with Left; it lands on
                        // the current destination. Focus can also arrive
                        // when the window takes focus back after a screen
                        // lost it: that is let through (refusing it would
                        // leave the window without focus and the remote
                        // dead), and TvShellFrame hands it to the screen
                        // once the screen has settled.
                        val target = currentRequester
                        if (requestedFocusDirection == FocusDirection.Left) {
                            onEnterFromScreen()
                            if (target != null) {
                                cancelFocusChange()
                                target.requestFocus()
                            }
                        }
                    }
                }
                .focusGroup(),
            horizontalAlignment = Alignment.CenterHorizontally,
        ) {
            TvHaloMark(40.dp, Modifier.padding(bottom = 12.dp))
            Box(Modifier.fillMaxWidth()) {
                if (litIndex >= 0 && haloPlaced) {
                    val shrink = (HaloSize - FocusedHaloSize) * litReveal
                    Box(
                        Modifier
                            .align(Alignment.TopCenter)
                            .offset(y = (haloTop.value - CaptionLiftDp * litReveal).dp + shrink / 2)
                            .size(HaloSize - shrink, (haloBottom.value - haloTop.value).dp - shrink)
                            .background(HaloColors.Accent.copy(alpha = 0.16f), CircleShape),
                    )
                }
                Column {
                    TvRailItems.forEachIndexed { index, item ->
                        RailSection(
                            item = item,
                            lit = index == litIndex,
                            motionTime = motionTimes.getValue(item).value,
                            onFocusChange = { focused ->
                                if (focused) focusedIndex = index else if (focusedIndex == index) focusedIndex = -1
                            },
                            modifier = Modifier.focusRequester(requesters.getValue(item)),
                            onClick = { onSelect(item) },
                        )
                    }
                }
            }
            Spacer(Modifier.weight(1f))
            TvSurface(
                onClick = onAccount,
                modifier = Modifier.size(56.dp).semantics { contentDescription = "Account" },
                cornerRadius = 28.dp,
                colors = TvSurfaceColors(Color.Transparent, HaloColors.SurfaceHigh),
                focusScale = 1f,
                contentAlignment = Alignment.Center,
            ) {
                AccountAvatar(graph, onClick = null, size = 40.dp)
            }
        }
    }
}

/**
 * One page's row: a rounded tile that fills while focused (except on the
 * current page, whose circle already marks it), its icon muted until focused
 * or current, and its caption fading in underneath as the icon rises.
 */
@Composable
private fun RailSection(
    item: TvRailItem,
    lit: Boolean,
    motionTime: Float,
    onFocusChange: (Boolean) -> Unit,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
) {
    Box(Modifier.fillMaxWidth().height(SectionPitch), contentAlignment = Alignment.Center) {
        TvSurface(
            onClick = onClick,
            modifier = modifier
                .fillMaxWidth()
                .height(TileHeight)
                .semantics {
                    contentDescription = item.label
                    selected = lit
                },
            cornerRadius = 12.dp,
            colors = TvSurfaceColors(rest = Color.Transparent, focused = if (lit) Color.Transparent else HaloColors.SurfaceHigh),
            focusScale = 1f,
            contentAlignment = Alignment.Center,
            onFocusChange = onFocusChange,
        ) { focused ->
            val reveal by animateFloatAsState(
                if (focused) 1f else 0f,
                tween(CaptionRevealMs, easing = OutCubic),
                label = "tv-rail-caption",
            )
            val lift = CaptionLiftDp * reveal
            val ink = when {
                lit -> HaloColors.Accent
                focused -> HaloColors.Text
                else -> HaloColors.TextDim
            }
            val motion = item.motion
            Icon(
                item.icon,
                contentDescription = null,
                tint = ink,
                modifier = Modifier
                    .offset(y = (-lift).dp)
                    .size(IconSize)
                    .graphicsLayer {
                        if (motion == null) return@graphicsLayer
                        scaleX = motion.value(RailMotionProperty.ScaleX, motionTime, 1f)
                        scaleY = motion.value(RailMotionProperty.ScaleY, motionTime, 1f)
                        rotationZ = motion.value(RailMotionProperty.Rotation, motionTime, 0f)
                        translationY = motion.value(RailMotionProperty.TranslateY, motionTime, 0f) *
                            IconSize.toPx() / 24f
                    },
            )
            if (reveal > 0f) {
                // Under the icon, or under the circle on the current page.
                val below = 3f + (if (lit) FocusedHaloSize.value / 2f else IconSize.value / 2f)
                Text(
                    item.label,
                    color = ink,
                    fontSize = 12.sp,
                    maxLines = 1,
                    textAlign = TextAlign.Center,
                    modifier = Modifier
                        .align(Alignment.Center)
                        .offset(y = (below - lift + 7f).dp)
                        .graphicsLayer { alpha = reveal },
                )
            }
        }
    }
}
