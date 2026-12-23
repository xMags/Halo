package com.lastprojects.halo.screens

import com.lastprojects.halo.api.PlayMeter
import com.lastprojects.halo.ui.monoStyle
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.lastprojects.halo.ui.HaloColors
import com.lastprojects.halo.ui.HaloIcons
import com.lastprojects.halo.ui.HaloRadius
import com.lastprojects.halo.ui.HaloSpacing
import com.lastprojects.halo.ui.HaloType

internal val SettingsCardShape = RoundedCornerShape(HaloRadius.Lg)

@Composable
internal fun SettingsGroupLabel(label: String) {
    Text(
        text = label.uppercase(),
        style = HaloType.Overline.copy(color = HaloColors.Accent),
        modifier = Modifier.padding(start = HaloSpacing.Xs, top = HaloSpacing.Md, bottom = HaloSpacing.Sm),
    )
}

@Composable
internal fun SettingsCard(content: @Composable ColumnScope.() -> Unit) {
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .clip(SettingsCardShape)
            .background(HaloColors.Glass)
            .border(1.dp, HaloColors.GlassBorder, SettingsCardShape),
        content = content,
    )
}

@Composable
internal fun SettingsLoadingCard(label: String) {
    SettingsCard {
        Row(
            Modifier.fillMaxWidth().padding(HaloSpacing.Md),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(HaloSpacing.Sm),
        ) {
            CircularProgressIndicator(color = HaloColors.Accent, strokeWidth = 2.dp, modifier = Modifier.size(18.dp))
            Text(label, style = HaloType.Body.copy(color = HaloColors.TextDim))
        }
    }
}

@Composable
internal fun SettingsStateCard(message: String) {
    SettingsCard {
        Text(
            text = message,
            style = HaloType.Body.copy(color = HaloColors.TextDim),
            modifier = Modifier.padding(HaloSpacing.Md),
        )
    }
}

@Composable
internal fun ErrorBanner(message: String) {
    Text(
        text = message,
        color = HaloColors.Danger,
        fontSize = 13.sp,
        modifier = Modifier
            .fillMaxWidth()
            .padding(bottom = HaloSpacing.Sm)
            .clip(RoundedCornerShape(HaloRadius.Md))
            .background(HaloColors.Danger.copy(alpha = 0.1f))
            .border(1.dp, HaloColors.Danger.copy(alpha = 0.25f), RoundedCornerShape(HaloRadius.Md))
            .padding(horizontal = HaloSpacing.Md, vertical = HaloSpacing.Sm + 2.dp),
    )
}

@Composable
internal fun EmptySettingsRow(message: String) {
    Text(
        text = message,
        color = HaloColors.TextDim,
        fontSize = 12.5.sp,
        modifier = Modifier.fillMaxWidth().padding(horizontal = HaloSpacing.Md, vertical = HaloSpacing.Sm + 4.dp),
    )
}

/** A row that opens a page of its own, with what that page holds in brief. */
@Composable
internal fun SettingLinkRow(label: String, value: String, onClick: () -> Unit, icon: ImageVector? = null) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clickable(role = Role.Button, onClick = onClick)
            .padding(horizontal = HaloSpacing.Md, vertical = 13.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        SettingRowIcon(icon, enabled = true)
        Text(label, color = HaloColors.Text, fontSize = 15.sp, modifier = Modifier.weight(1f))
        Text(value, color = HaloColors.TextDim, fontSize = 14.sp, maxLines = 1)
        Icon(
            imageVector = HaloIcons.ChevronLeft,
            contentDescription = null,
            tint = HaloColors.TextDim,
            modifier = Modifier.padding(start = HaloSpacing.Xs).size(18.dp).rotate(180f),
        )
    }
}

@Composable
internal fun SettingValueRow(
    label: String,
    value: String,
    enabled: Boolean,
    onClick: () -> Unit,
    icon: ImageVector? = null,
) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clickable(enabled = enabled, role = Role.Button, onClick = onClick)
            .padding(horizontal = HaloSpacing.Md, vertical = 13.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        SettingRowIcon(icon, enabled)
        Text(label, color = if (enabled) HaloColors.Text else HaloColors.TextDim, fontSize = 15.sp, modifier = Modifier.weight(1f))
        Text(value, color = HaloColors.TextDim, fontSize = 14.sp, maxLines = 1)
        Icon(
            imageVector = HaloIcons.ChevronDown,
            contentDescription = null,
            tint = HaloColors.TextDim,
            modifier = Modifier.padding(start = HaloSpacing.Xs).size(15.dp).rotate(-90f),
        )
    }
}

@Composable
internal fun AutoplayRow(enabled: Boolean, interactive: Boolean, busy: Boolean, onChange: (Boolean) -> Unit) {
    SettingSwitchRow(
        label = "Autoplay next episode",
        icon = HaloIcons.Autoplay,
        checked = enabled,
        interactive = interactive,
        busy = busy,
        onChange = onChange,
    )
}

/** A label, an optional line under it, and a switch; a spinner while the change saves. */
@Composable
internal fun SettingSwitchRow(
    label: String,
    checked: Boolean,
    interactive: Boolean,
    busy: Boolean,
    onChange: (Boolean) -> Unit,
    detail: String? = null,
    icon: ImageVector? = null,
) {
    Row(
        modifier = Modifier.fillMaxWidth().padding(horizontal = HaloSpacing.Md, vertical = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        SettingRowIcon(icon, interactive)
        Column(Modifier.weight(1f).padding(end = HaloSpacing.Sm)) {
            Text(
                label,
                color = if (interactive) HaloColors.Text else HaloColors.TextDim,
                fontSize = 15.sp,
            )
            if (detail != null) {
                Text(detail, color = HaloColors.TextFaint, fontSize = 12.5.sp)
            }
        }
        if (busy) {
            CircularProgressIndicator(color = HaloColors.Accent, strokeWidth = 2.dp, modifier = Modifier.size(24.dp))
        } else {
            HaloSwitch(
                checked = checked,
                enabled = interactive,
                contentDescription = label,
                onCheckedChange = onChange,
            )
        }
    }
}

@Composable
internal fun HaloSwitch(
    checked: Boolean,
    enabled: Boolean,
    contentDescription: String,
    onCheckedChange: (Boolean) -> Unit,
) {
    Box(
        modifier = Modifier
            .width(48.dp)
            .height(28.dp)
            .clip(RoundedCornerShape(HaloRadius.Pill))
            .background(
                when {
                    checked && enabled -> HaloColors.Accent
                    checked -> HaloColors.Accent.copy(alpha = 0.45f)
                    else -> HaloColors.wash(0.16f)
                },
            )
            .toggleable(
                value = checked,
                enabled = enabled,
                role = Role.Switch,
                onValueChange = onCheckedChange,
            )
            .semantics { this.contentDescription = contentDescription }
            .padding(3.dp),
    ) {
        Box(
            Modifier
                .align(if (checked) Alignment.CenterEnd else Alignment.CenterStart)
                .size(22.dp)
                .clip(RoundedCornerShape(HaloRadius.Pill))
                .background(Color.White),
        )
    }
}

@Composable
internal fun StaticSettingRow(label: String, value: String, icon: ImageVector? = null) {
    Row(
        modifier = Modifier.fillMaxWidth().padding(horizontal = HaloSpacing.Md, vertical = 13.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        SettingRowIcon(icon, enabled = true)
        Text(label, color = HaloColors.Text, fontSize = 15.sp, modifier = Modifier.weight(1f))
        // The value fills its half and aligns to the far edge, so it lands on the
        // same right margin as the status dot and the switches in the rows around
        // it. Shrinking the slot to the text instead would strand it mid-row: a
        // Row places weighted children in sequence and leaves the slack at the end.
        Text(
            value,
            color = HaloColors.TextDim,
            fontSize = 14.sp,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            textAlign = TextAlign.End,
            modifier = Modifier.padding(start = HaloSpacing.Md).weight(1f),
        )
    }
}

/** What the plan still plays, with when the count starts again. */
@Composable
internal fun PlayMeterSettingRow(meter: PlayMeter) {
    Row(
        modifier = Modifier.fillMaxWidth().padding(horizontal = HaloSpacing.Md, vertical = 13.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        SettingRowIcon(HaloIcons.Clock, enabled = true)
        Column(Modifier.weight(1f)) {
            Text(meter.text, color = HaloColors.Text, fontSize = 15.sp)
            if (meter.detail.isNotEmpty()) Text(meter.detail, color = HaloColors.TextDim, fontSize = 13.sp)
        }
        PlayMeterTrack(meter, Modifier.padding(start = HaloSpacing.Md).width(72.dp))
    }
}

/**
 * Who this is: the account's picture, its name and a mono caption (the plan,
 * or the account kind), heading the account card as the desktop's does.
 */
@Composable
internal fun ProfileRow(name: String, caption: String, avatar: @Composable () -> Unit) {
    Row(
        modifier = Modifier.fillMaxWidth().padding(horizontal = HaloSpacing.Md, vertical = 14.dp),
        horizontalArrangement = Arrangement.spacedBy(14.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        avatar()
        Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
            Text(
                text = name,
                color = HaloColors.Text,
                fontSize = 17.sp,
                fontWeight = FontWeight.SemiBold,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            Text(
                text = caption,
                style = monoStyle(11.5.sp, FontWeight.Bold, color = HaloColors.AccentInk, letterSpacing = 1.sp),
                maxLines = 1,
            )
        }
    }
}

@Composable
internal fun StatusRow(connected: Boolean, icon: ImageVector? = null) {
    Row(
        modifier = Modifier.fillMaxWidth().padding(horizontal = HaloSpacing.Md, vertical = 13.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        SettingRowIcon(icon, enabled = true)
        Text("Status", color = HaloColors.Text, fontSize = 15.sp, modifier = Modifier.weight(1f))
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            val color = if (connected) HaloColors.Success else HaloColors.Danger
            Box(Modifier.size(7.dp).clip(RoundedCornerShape(HaloRadius.Pill)).background(color))
            Text(if (connected) "Connected" else "Unavailable", color = color, fontSize = 14.sp, fontWeight = FontWeight.Medium)
        }
    }
}

@Composable
internal fun ActionSettingRow(label: String, onClick: () -> Unit, icon: ImageVector? = null) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clickable(role = Role.Button, onClick = onClick)
            .padding(horizontal = HaloSpacing.Md, vertical = 13.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        SettingRowIcon(icon, enabled = true)
        Text(label, color = HaloColors.Accent, fontSize = 15.sp, fontWeight = FontWeight.SemiBold, modifier = Modifier.weight(1f))
        Icon(
            imageVector = HaloIcons.ChevronDown,
            contentDescription = null,
            tint = HaloColors.TextDim,
            modifier = Modifier.size(15.dp).rotate(-90f),
        )
    }
}

/**
 * A row's leading glyph, in the row's text colour, as the desktop's settings
 * rows draw theirs. Nothing at all when the row has none.
 */
@Composable
private fun SettingRowIcon(icon: ImageVector?, enabled: Boolean) {
    if (icon == null) return
    Icon(
        imageVector = icon,
        contentDescription = null,
        tint = if (enabled) HaloColors.Text else HaloColors.TextDim,
        modifier = Modifier.padding(end = 14.dp).size(20.dp),
    )
}

@Composable
internal fun SettingsDivider() {
    Spacer(Modifier.fillMaxWidth().height(1.dp).background(HaloColors.Hairline))
}
