package com.lastprojects.halo.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.TextUnit
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.lastprojects.halo.browse.Medal
import com.lastprojects.halo.browse.MedalFinish

/**
 * A source's quality as a medal: gold for 4K, silver for Full HD, bronze for
 * HD and a plain badge below that. The resolution sits on a dark plate in the
 * metal's own colour, and the tag beside it (`HDR`, `DV`, or the tier) is cut
 * into the metal. A badge with no tag gives its plate the whole width rather
 * than leaving an empty box beside it.
 */
/** The regular medal's width, for layouts that leave room for one. */
internal val QualityMedalWidth = 96.dp

/** How big a medal is drawn. */
internal enum class MedalSize(
    val width: Dp,
    val height: Dp,
    val corner: Dp,
    val rim: Dp,
    val plateMinWidth: Dp,
    val platePadding: Dp,
    val plateText: TextUnit,
    val tagText: TextUnit,
) {
    /** Inline with a line of facts, about as tall as their text. */
    Compact(70.dp, 22.dp, 5.dp, 2.dp, 34.dp, 4.dp, 11.sp, 8.5.sp),
    Regular(QualityMedalWidth, 30.dp, 6.dp, 3.dp, 48.dp, 6.dp, 13.sp, 10.5.sp),
    /** A source's own header, where the medal leads. */
    Large(112.dp, 36.dp, 6.dp, 3.dp, 56.dp, 6.dp, 15.sp, 12.sp),
}

@Composable
internal fun QualityMedal(medal: Medal, modifier: Modifier = Modifier, size: MedalSize = MedalSize.Regular) {
    val finish = finishOf(medal.finish, light = !LocalHaloPalette.current.isDark)
    val shape = RoundedCornerShape(size.corner)
    val description = listOfNotNull(medal.plate, medal.tag).joinToString(" ")
    Row(
        modifier = modifier
            .size(width = size.width, height = size.height)
            .clip(shape)
            .background(finish.rim)
            .border(1.dp, finish.edge, shape)
            .padding(size.rim)
            .clearAndSetSemantics { contentDescription = description },
        verticalAlignment = Alignment.CenterVertically,
    ) {
        val plate = Modifier
            .fillMaxHeight()
            .clip(RoundedCornerShape(size.corner - 2.dp))
            .background(finish.plate)
            .padding(horizontal = size.platePadding)
        Box(
            modifier = if (medal.tag == null) plate.weight(1f) else plate.widthIn(min = size.plateMinWidth),
            contentAlignment = Alignment.Center,
        ) {
            Text(
                text = medal.plate,
                style = monoStyle(size.plateText, FontWeight.ExtraBold, letterSpacing = 0.5.sp)
                    .copy(brush = finish.ink),
                maxLines = 1,
            )
        }
        medal.tag?.let { tag ->
            Box(Modifier.weight(1f), contentAlignment = Alignment.Center) {
                Text(
                    text = tag,
                    style = monoStyle(
                        size.tagText,
                        FontWeight.ExtraBold,
                        color = finish.tagInk,
                        letterSpacing = 1.sp,
                    ),
                    maxLines = 1,
                )
            }
        }
    }
}

private class Finish(
    val rim: Brush,
    val edge: Color,
    val plate: Color,
    val ink: Brush,
    val tagInk: Color,
)

/** A struck metal: light at the top, a hard fold at the middle, light again below. */
private fun metal(top: Long, upper: Long, lower: Long, bottom: Long) = Brush.verticalGradient(
    0f to Color(top),
    0.46f to Color(upper),
    0.54f to Color(lower),
    1f to Color(bottom),
)

private val MetalEdge = Color.Black.copy(alpha = 0.35f)
private val MetalPlate = Color(0xFF0B0B0D)

private val Gold = Finish(
    rim = metal(0xFFF8E7A6, 0xFFE7C25C, 0xFFC79A2E, 0xFFEBCC72),
    edge = MetalEdge,
    plate = MetalPlate,
    ink = Brush.verticalGradient(listOf(Color(0xFFF8E7A6), Color(0xFFD3A63A))),
    tagInk = Color(0xFF14100A),
)

private val Silver = Finish(
    rim = metal(0xFFF4F6F9, 0xFFC9CFD8, 0xFF959DAA, 0xFFDDE2E8),
    edge = MetalEdge,
    plate = MetalPlate,
    ink = Brush.verticalGradient(listOf(Color.White, Color(0xFFAEB6C2))),
    tagInk = Color(0xFF15181D),
)

private val Bronze = Finish(
    rim = metal(0xFFF3CFAC, 0xFFCF9468, 0xFFA2663D, 0xFFDDAA80),
    edge = MetalEdge,
    plate = MetalPlate,
    ink = Brush.verticalGradient(listOf(Color(0xFFF6D2AE), Color(0xFFC08356))),
    tagInk = Color(0xFF1C120B),
)

private val Plain = Finish(
    rim = Brush.verticalGradient(listOf(Color.White.copy(alpha = 0.10f), Color.White.copy(alpha = 0.10f))),
    edge = Color.White.copy(alpha = 0.12f),
    plate = Color(0xFF18181B),
    ink = Brush.verticalGradient(listOf(Color.White.copy(alpha = 0.6f), Color.White.copy(alpha = 0.6f))),
    tagInk = Color.White.copy(alpha = 0.45f),
)

/** The plain badge on the light page: the desktop's light badge colours. The metals are the same in both schemes. */
private val PlainLight = Finish(
    rim = Brush.verticalGradient(listOf(Color.Black.copy(alpha = 0.078f), Color.Black.copy(alpha = 0.078f))),
    edge = Color.Black.copy(alpha = 0.122f),
    plate = Color(0xFF4A4A52),
    ink = Brush.verticalGradient(listOf(Color(0xFFF4F4F6), Color(0xFFF4F4F6))),
    tagInk = Color.Black.copy(alpha = 0.659f),
)

private fun finishOf(finish: MedalFinish, light: Boolean): Finish = when (finish) {
    MedalFinish.Gold -> Gold
    MedalFinish.Silver -> Silver
    MedalFinish.Bronze -> Bronze
    MedalFinish.Plain -> if (light) PlainLight else Plain
}
