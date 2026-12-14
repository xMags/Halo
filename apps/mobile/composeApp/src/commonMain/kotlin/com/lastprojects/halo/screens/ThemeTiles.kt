package com.lastprojects.halo.screens

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.clipRect
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.lastprojects.halo.storage.ThemeChoice
import com.lastprojects.halo.ui.HaloColors
import com.lastprojects.halo.ui.HaloSpacing

private val TileShape = RoundedCornerShape(6.dp)
private val PreviewHeight = 64.dp

/** The tiles in the desktop's order. */
private val TileOrder = listOf(
    ThemeChoice.Light to "Light",
    ThemeChoice.Dark to "Dark",
    ThemeChoice.System to "System",
)

/**
 * The theme row: its label and hint, then Light, Dark and System as three
 * tiles, each a tiny window in its scheme's colours (System half of each).
 * Ported from the desktop's Appearance row.
 */
@Composable
internal fun ThemeSettingRow(choice: ThemeChoice, onChoose: (ThemeChoice) -> Unit) {
    Column(
        modifier = Modifier.fillMaxWidth().padding(HaloSpacing.Md),
        verticalArrangement = Arrangement.spacedBy(HaloSpacing.Sm + 4.dp),
    ) {
        Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
            Text("Theme", color = HaloColors.Text, fontSize = 15.sp)
            Text("System follows your device's setting", color = HaloColors.TextDim, fontSize = 13.sp)
        }
        Row(
            modifier = Modifier.fillMaxWidth().selectableGroup(),
            horizontalArrangement = Arrangement.spacedBy(HaloSpacing.Sm),
        ) {
            TileOrder.forEach { (tileChoice, label) ->
                ThemeTile(
                    choice = tileChoice,
                    label = label,
                    chosen = tileChoice == choice,
                    onClick = { onChoose(tileChoice) },
                    modifier = Modifier.weight(1f),
                )
            }
        }
    }
}

@Composable
private fun ThemeTile(
    choice: ThemeChoice,
    label: String,
    chosen: Boolean,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val accent = HaloColors.Accent
    Column(
        modifier = modifier
            .clip(TileShape)
            .background(if (chosen) accent.copy(alpha = 0.12f) else HaloColors.FieldFill)
            .border(if (chosen) 2.dp else 1.dp, if (chosen) accent else HaloColors.Hairline, TileShape)
            .selectable(selected = chosen, role = Role.RadioButton, onClick = onClick)
            .padding(10.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(10.dp),
    ) {
        Canvas(Modifier.fillMaxWidth().height(PreviewHeight)) {
            when (choice) {
                ThemeChoice.Light -> drawPreview(PreviewColors.Light, accent)
                ThemeChoice.Dark -> drawPreview(PreviewColors.Dark, accent)
                ThemeChoice.System -> {
                    drawPreview(PreviewColors.Light, accent)
                    clipRect(left = size.width / 2f) { drawPreview(PreviewColors.Dark, accent) }
                }
            }
        }
        Text(label, color = HaloColors.Text, fontSize = 13.sp)
    }
}

/** The tiny window's colours: the desktop tiles' own, neutral so the three read as one set. */
private class PreviewColors(val ground: Color, val edge: Color, val sidebar: Color, val line: Color) {
    companion object {
        val Light = PreviewColors(Color(0xFFF3F3F3), Color(0xFFD6D6D6), Color(0xFFE5E5E5), Color(0xFFC8C8C8))
        val Dark = PreviewColors(Color(0xFF202020), Color(0xFF3A3A3A), Color(0xFF2B2B2B), Color(0xFF5A5A5A))
    }
}

/** A window with a sidebar and three lines of text, the last in the accent; the desktop's preview in dp. */
private fun DrawScope.drawPreview(colors: PreviewColors, accent: Color) {
    val unit = 1.dp.toPx()
    val radius = CornerRadius(4 * unit)
    drawRoundRect(colors.ground, cornerRadius = radius)
    drawRoundRect(colors.edge, cornerRadius = radius, style = Stroke(width = unit))
    val inset = 6 * unit
    drawRoundRect(
        colors.sidebar,
        topLeft = Offset(inset, inset),
        size = Size(16 * unit, size.height - inset * 2),
        cornerRadius = CornerRadius(2 * unit),
    )
    val textLeft = 28 * unit
    val textWidth = size.width - textLeft - 8 * unit
    val lineHeight = 6 * unit
    val pill = CornerRadius(lineHeight / 2f)
    drawRoundRect(colors.line, Offset(textLeft, 10 * unit), Size(textWidth, lineHeight), pill)
    drawRoundRect(colors.line, Offset(textLeft, 22 * unit), Size(textWidth * 0.7f, lineHeight), pill)
    drawRoundRect(accent, Offset(textLeft, 34 * unit), Size(textWidth * 0.45f, lineHeight), pill)
}
