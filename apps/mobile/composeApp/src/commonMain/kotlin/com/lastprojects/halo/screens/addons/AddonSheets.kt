package com.lastprojects.halo.screens.addons

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.asPaddingValues
import androidx.compose.foundation.layout.ime
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.lastprojects.halo.screens.SettingSwitchRow
import com.lastprojects.halo.ui.HaloColors
import com.lastprojects.halo.ui.HaloRadius
import com.lastprojects.halo.ui.HaloSpacing
import com.lastprojects.halo.ui.HaloType
import com.lastprojects.halo.ui.SheetScaffold
import io.ktor.http.Url

private val FieldShape = RoundedCornerShape(HaloRadius.Md)
private val ButtonShape = RoundedCornerShape(HaloRadius.Md + 2.dp)

/**
 * Adds an add-on in two steps: its address, then what it adds, read from its
 * manifest on this device, before anything is installed.
 *
 * @param busy an install is being saved.
 * @param error why the last install failed, from the session.
 * @param canInstallForEveryone the viewer is an admin, who can also install it for every account.
 */
@Composable
internal fun AddAddonSheet(
    visible: Boolean,
    previewer: AddonPreviewer,
    onPreview: (String) -> Unit,
    busy: Boolean,
    error: String?,
    canInstallForEveryone: Boolean,
    onInstall: (url: String, forEveryone: Boolean) -> Unit,
    onDismiss: () -> Unit,
    bottomClearance: Dp,
) {
    var address by remember { mutableStateOf("") }
    var forEveryone by remember { mutableStateOf(false) }
    // Each opening starts on an empty address.
    LaunchedEffect(visible) {
        if (visible) {
            address = ""
            forEveryone = false
        }
    }
    SheetScaffold(
        visible = visible,
        onDismiss = onDismiss,
        bottomPadding = HaloSpacing.Lg,
        bottomClearance = aboveKeyboard(bottomClearance),
    ) {
        when (val state = previewer.state) {
            is AddonPreviewState.Ready -> {
                SheetTitle("Add an add-on")
                PreviewCard(state)
                if (canInstallForEveryone) {
                    SettingSwitchRow(
                        label = "Install for everyone",
                        detail = "Every account on this server gets it.",
                        checked = forEveryone,
                        interactive = !busy,
                        busy = false,
                        onChange = { forEveryone = it },
                    )
                }
                error?.let { SheetError(it) }
                SheetButtons(
                    primary = if (busy) "Installing…" else "Install",
                    primaryEnabled = !busy,
                    onPrimary = { onInstall(state.url, forEveryone) },
                    secondary = "Back",
                    onSecondary = previewer::reset,
                )
            }
            else -> {
                val checking = state == AddonPreviewState.Checking
                SheetTitle("Add an add-on")
                SheetText("You'll see what it adds before installing it.")
                AddressField(
                    value = address,
                    label = "Its address",
                    enabled = !checking,
                    onValueChange = { address = it },
                    onDone = { if (address.isNotBlank()) onPreview(address) },
                )
                (state as? AddonPreviewState.Failed)?.let { SheetError(it.message) }
                SheetButtons(
                    primary = if (checking) "Checking…" else "Next",
                    primaryEnabled = !checking && address.isNotBlank(),
                    onPrimary = { onPreview(address) },
                    secondary = "Cancel",
                    onSecondary = onDismiss,
                )
            }
        }
    }
}

@Composable
private fun PreviewCard(state: AddonPreviewState.Ready) {
    val summary = state.summary
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .padding(horizontal = HaloSpacing.Lg, vertical = HaloSpacing.Sm)
            .clip(RoundedCornerShape(HaloRadius.Lg))
            .background(HaloColors.wash(0.05f))
            .border(1.dp, HaloColors.Hairline, RoundedCornerShape(HaloRadius.Lg))
            .padding(HaloSpacing.Md),
        verticalArrangement = Arrangement.spacedBy(HaloSpacing.Sm),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(HaloSpacing.Md)) {
            AddonLogo(state.logo, 44.dp)
            Column(Modifier.weight(1f)) {
                Text(
                    text = state.manifest.name.ifBlank { "Unnamed add-on" },
                    color = HaloColors.Text,
                    fontSize = 16.sp,
                    fontWeight = FontWeight.SemiBold,
                    maxLines = 2,
                    overflow = TextOverflow.Ellipsis,
                )
                val line = listOf("Version ${state.manifest.version}", summary.forLine).filter { it.isNotBlank() }
                Text(line.joinToString(" · "), color = HaloColors.TextMeta, fontSize = 12.5.sp)
            }
        }
        AddonKindChips(summary.kinds)
        if (summary.catalogNames.isNotEmpty()) {
            Text(
                text = "Catalogs: " + summary.catalogNames.joinToString(", "),
                color = HaloColors.TextMeta,
                fontSize = 12.5.sp,
                maxLines = 3,
                overflow = TextOverflow.Ellipsis,
            )
        }
        if (summary.kinds.isEmpty()) {
            Text(
                text = "This add-on doesn't declare anything Halo uses: no catalogs, details, streams or subtitles.",
                color = HaloColors.Gold,
                fontSize = 12.5.sp,
            )
        }
    }
}

/** What [ConfigureAddonSheet] is doing. */
internal enum class AddressChange {
    /** Opening the add-on's own settings page, then taking the link it gives. */
    Configure,

    /** Taking a new address straight away. */
    Replace,
}

/**
 * Changes an add-on's address in its place in the list. Configuring first
 * says the browser is about to open a page outside Halo, then waits for the
 * link that page gives back.
 */
@Composable
internal fun ConfigureAddonSheet(
    view: AddonView?,
    mode: AddressChange,
    busy: Boolean,
    error: String?,
    onSave: (String) -> Unit,
    onDismiss: () -> Unit,
    bottomClearance: Dp,
) {
    val uriHandler = LocalUriHandler.current
    var link by remember { mutableStateOf("") }
    var opened by remember { mutableStateOf(false) }
    LaunchedEffect(view?.entry?.id, mode) {
        link = ""
        opened = false
    }
    SheetScaffold(
        visible = view != null,
        onDismiss = onDismiss,
        bottomPadding = HaloSpacing.Lg,
        bottomClearance = aboveKeyboard(bottomClearance),
    ) {
        val shown = view ?: return@SheetScaffold
        val page = shown.configureUrl
        if (mode == AddressChange.Configure && page != null && !opened) {
            val site = runCatching { Url(page).host }.getOrNull().orEmpty().ifBlank { "This page" }
            SheetTitle("You're leaving Halo")
            SheetText("$site isn't part of Halo. ${shown.name}'s settings page opens there, in your browser.")
            SheetButtons(
                primary = "Open settings page",
                primaryEnabled = true,
                onPrimary = {
                    opened = runCatching { uriHandler.openUri(page) }.isSuccess
                },
                secondary = "Cancel",
                onSecondary = onDismiss,
            )
            return@SheetScaffold
        }
        if (mode == AddressChange.Configure) {
            SheetTitle("Configure ${shown.name}")
            SheetText("Finish on the add-on's page in your browser, then paste the link it gives you here.")
        } else {
            SheetTitle("Change its address")
            SheetText("Paste ${shown.name}'s new address. It keeps its place in your list.")
        }
        AddressField(
            value = link,
            label = "Paste the new link",
            enabled = !busy,
            onValueChange = { link = it },
            onDone = { if (link.isNotBlank()) onSave(link) },
        )
        error?.let { SheetError(it) }
        SheetButtons(
            primary = if (busy) "Saving…" else "Save",
            primaryEnabled = !busy && link.isNotBlank(),
            onPrimary = { onSave(link) },
            secondary = "Cancel",
            onSecondary = onDismiss,
        )
    }
}

/**
 * The sheet's clearance with the keyboard open: these are the only sheets
 * with a text field, and their buttons would sit under it.
 */
@Composable
private fun aboveKeyboard(clearance: Dp): Dp =
    maxOf(clearance, WindowInsets.ime.asPaddingValues().calculateBottomPadding())

@Composable
private fun SheetTitle(text: String) {
    Text(
        text = text,
        style = HaloType.Heading,
        modifier = Modifier.padding(start = HaloSpacing.Lg, end = HaloSpacing.Lg, top = HaloSpacing.Sm),
    )
}

@Composable
private fun SheetText(text: String) {
    Text(
        text = text,
        style = HaloType.Caption.copy(fontSize = 13.sp, lineHeight = 19.sp),
        modifier = Modifier.padding(horizontal = HaloSpacing.Lg, vertical = HaloSpacing.Xs + 2.dp),
    )
}

@Composable
private fun SheetError(text: String) {
    Text(
        text = text,
        color = HaloColors.Danger,
        fontSize = 13.sp,
        modifier = Modifier.padding(horizontal = HaloSpacing.Lg, vertical = HaloSpacing.Xs),
    )
}

@Composable
private fun AddressField(
    value: String,
    label: String,
    enabled: Boolean,
    onValueChange: (String) -> Unit,
    onDone: () -> Unit,
) {
    Column(Modifier.padding(horizontal = HaloSpacing.Lg, vertical = HaloSpacing.Sm)) {
        Text(label, color = HaloColors.TextMeta, fontSize = 12.5.sp, modifier = Modifier.padding(bottom = 6.dp))
        BasicTextField(
            value = value,
            onValueChange = onValueChange,
            enabled = enabled,
            singleLine = true,
            textStyle = TextStyle(color = HaloColors.Text, fontSize = 14.sp),
            cursorBrush = SolidColor(HaloColors.Accent),
            keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Uri, imeAction = ImeAction.Done, autoCorrectEnabled = false),
            keyboardActions = KeyboardActions(onDone = { onDone() }),
            modifier = Modifier
                .fillMaxWidth()
                .clip(FieldShape)
                .background(HaloColors.InputFill)
                .border(1.dp, HaloColors.InputEdge, FieldShape)
                .semantics { contentDescription = label }
                .padding(horizontal = 12.dp, vertical = 12.dp),
            decorationBox = { input ->
                Box {
                    if (value.isEmpty()) Text("https://…/manifest.json", color = HaloColors.TextDim, fontSize = 14.sp)
                    input()
                }
            },
        )
    }
}

@Composable
private fun SheetButtons(
    primary: String,
    primaryEnabled: Boolean,
    onPrimary: () -> Unit,
    secondary: String,
    onSecondary: () -> Unit,
) {
    Column(
        modifier = Modifier.padding(start = HaloSpacing.Lg, end = HaloSpacing.Lg, top = HaloSpacing.Md),
        verticalArrangement = Arrangement.spacedBy(HaloSpacing.Sm + 2.dp),
    ) {
        SheetButton(
            label = primary,
            labelColor = HaloColors.OnAccent,
            fill = if (primaryEnabled) HaloColors.Accent else HaloColors.Accent.copy(alpha = 0.45f),
            border = Color.Transparent,
            enabled = primaryEnabled,
            onClick = onPrimary,
        )
        SheetButton(
            label = secondary,
            labelColor = HaloColors.Text,
            fill = HaloColors.wash(0.06f),
            border = HaloColors.GlassBorder,
            enabled = true,
            onClick = onSecondary,
        )
    }
}

@Composable
private fun SheetButton(
    label: String,
    labelColor: Color,
    fill: Color,
    border: Color,
    enabled: Boolean,
    onClick: () -> Unit,
) {
    Box(
        modifier = Modifier
            .fillMaxWidth()
            .height(50.dp)
            .clip(ButtonShape)
            .background(fill)
            .border(1.dp, border, ButtonShape)
            .clickable(enabled = enabled, role = Role.Button, onClick = onClick),
        contentAlignment = Alignment.Center,
    ) {
        Text(text = label, color = labelColor, fontSize = 15.sp, fontWeight = FontWeight.SemiBold)
    }
}

/** A small spinner the size of a row's control. */
@Composable
internal fun RowSpinner() {
    CircularProgressIndicator(color = HaloColors.Accent, strokeWidth = 2.dp, modifier = Modifier.size(20.dp))
}
