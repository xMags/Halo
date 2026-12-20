package com.lastprojects.halo.ui

import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.PathFillType
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.graphics.vector.PathParser
import androidx.compose.ui.unit.dp

/** One shape of a glyph: SVG path data, filled or stroked as its source file draws it. */
internal sealed interface GlyphLayer {
    val pathData: String
    val alpha: Float
}

internal class FillLayer(override val pathData: String, val evenOdd: Boolean, override val alpha: Float) : GlyphLayer

internal class StrokeLayer(override val pathData: String, val width: Float, override val alpha: Float) : GlyphLayer

internal fun fill(pathData: String, evenOdd: Boolean = false, alpha: Float = 1f): GlyphLayer =
    FillLayer(pathData, evenOdd, alpha)

/** Strokes in both icon sets have round caps and joins. */
internal fun stroke(pathData: String, width: Float, alpha: Float = 1f): GlyphLayer =
    StrokeLayer(pathData, width, alpha)

/**
 * A glyph on a square `viewport`, the size of its SVG's viewBox. It lays out
 * as 24dp when nothing sizes it, as the Material icons it replaced did.
 * Paint is opaque white only because it must be something: `Icon` tints it.
 */
internal fun glyph(viewport: Float, vararg layers: GlyphLayer): ImageVector =
    ImageVector.Builder(
        defaultWidth = 24.dp,
        defaultHeight = 24.dp,
        viewportWidth = viewport,
        viewportHeight = viewport,
    ).apply {
        layers.forEach { layer ->
            val nodes = PathParser().parsePathString(layer.pathData).toNodes()
            when (layer) {
                is FillLayer -> addPath(
                    pathData = nodes,
                    pathFillType = if (layer.evenOdd) PathFillType.EvenOdd else PathFillType.NonZero,
                    fill = SolidColor(Color.White),
                    fillAlpha = layer.alpha,
                )
                is StrokeLayer -> addPath(
                    pathData = nodes,
                    fill = null,
                    stroke = SolidColor(Color.White),
                    strokeAlpha = layer.alpha,
                    strokeLineWidth = layer.width,
                    strokeLineCap = StrokeCap.Round,
                    strokeLineJoin = StrokeJoin.Round,
                )
            }
        }
    }.build()
