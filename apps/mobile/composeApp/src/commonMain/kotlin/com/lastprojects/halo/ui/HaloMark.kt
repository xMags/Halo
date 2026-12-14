package com.lastprojects.halo.ui

import androidx.compose.foundation.Canvas
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.BlendMode
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Paint
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.drawIntoCanvas
import androidx.compose.ui.graphics.drawscope.rotate
import androidx.compose.ui.unit.dp

/**
 * The Halo mark: an H whose crossbar is a tilted ring, passing behind the H
 * at the top and in front of it at the bottom. The H takes [accent] and the
 * ring [ink], so the ring reads on a light page as well as a dark one. The
 * bars stand clear of the front half of the ring; that gap is cut out of the
 * bars, not painted, so the mark sits on any surface. The same drawing as
 * the desktop app's, on a 64-unit square.
 */
@Composable
internal fun HaloMark(
    modifier: Modifier = Modifier,
    accent: Color = HaloColors.AccentFill,
    ink: Color = HaloColors.Text,
) {
    Canvas(modifier) {
        val unit = size.minDimension / MarkUnits
        // At or below this the ring would thin past a pixel, so it is heavier.
        val small = size.minDimension <= SmallMark.toPx()
        val ringWidth = (if (small) 7f else 5f) * unit
        val clearance = (if (small) 3f else 5f) * unit
        val origin = Offset((size.width - unit * MarkUnits) / 2f, (size.height - unit * MarkUnits) / 2f)
        val ringTopLeft = origin + Offset(5f * unit, 24.5f * unit)
        val ringSize = Size(54f * unit, 19f * unit)
        val pivot = origin + Offset(32f * unit, 34f * unit)

        fun DrawScope.ringHalf(front: Boolean, color: Color, width: Float, blendMode: BlendMode = BlendMode.SrcOver) {
            rotate(degrees = RingTiltDegrees, pivot = pivot) {
                drawArc(
                    color = color,
                    // Clockwise from three o'clock: the front half runs through six.
                    startAngle = if (front) 0f else 180f,
                    sweepAngle = 180f,
                    useCenter = false,
                    topLeft = ringTopLeft,
                    size = ringSize,
                    style = Stroke(width = width, cap = StrokeCap.Round),
                    blendMode = blendMode,
                )
            }
        }

        ringHalf(front = false, color = ink, width = ringWidth)
        // The bars on a layer of their own, so the gap cut for the front of
        // the ring takes them away and leaves the back half and the page.
        drawIntoCanvas { canvas -> canvas.saveLayer(Rect(Offset.Zero, size), Paint()) }
        val barSize = Size(12f * unit, 50f * unit)
        val barCorner = CornerRadius(6f * unit)
        drawRoundRect(accent, origin + Offset(13f * unit, 7f * unit), barSize, barCorner)
        drawRoundRect(accent, origin + Offset(39f * unit, 7f * unit), barSize, barCorner)
        ringHalf(front = true, color = Color.Black, width = ringWidth + clearance, blendMode = BlendMode.Clear)
        drawIntoCanvas { canvas -> canvas.restore() }
        ringHalf(front = true, color = ink, width = ringWidth)
    }
}

private const val MarkUnits = 64f
private const val RingTiltDegrees = -16f
private val SmallMark = 24.dp
