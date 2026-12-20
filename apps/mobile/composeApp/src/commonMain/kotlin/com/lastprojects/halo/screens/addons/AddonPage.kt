package com.lastprojects.halo.screens.addons

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.lastprojects.halo.SessionGraph
import com.lastprojects.halo.addons.addonLinkFromPaste
import com.lastprojects.halo.screens.ErrorBanner
import com.lastprojects.halo.screens.ScreenHeader
import com.lastprojects.halo.screens.SettingSwitchRow
import com.lastprojects.halo.screens.addonUsePending
import com.lastprojects.halo.screens.SettingsCard
import com.lastprojects.halo.screens.SettingsDivider
import com.lastprojects.halo.screens.SettingsGroupLabel
import com.lastprojects.halo.screens.SettingsLoadingCard
import com.lastprojects.halo.screens.SettingsStateCard
import com.lastprojects.halo.screens.rememberSettingsSession
import com.lastprojects.halo.ui.ConfirmSheet
import com.lastprojects.halo.ui.HaloColors
import com.lastprojects.halo.ui.HaloIcons
import com.lastprojects.halo.ui.HaloRadius
import com.lastprojects.halo.ui.HaloSpacing
import com.lastprojects.halo.ui.HaloType
import com.lastprojects.halo.ui.LocalHazeState
import com.lastprojects.halo.ui.glassSource
import com.lastprojects.halo.ui.rememberResponsive
import dev.chrisbanes.haze.rememberHazeState

/** A description longer than this many lines folds behind "Show more". */
private const val FoldedDescriptionLines = 4

/**
 * One add-on's page: what it adds and is for, whether its catalogs are on
 * Home, its own settings page, a new address, and uninstalling it. Its
 * address is never shown: it often carries a key.
 *
 * Found by [id]; a new address gives the add-on a new id, so after one is
 * saved the page follows the add-on by that address instead. When it is gone
 * (uninstalled, here or elsewhere), the page goes back.
 */
@Composable
internal fun AddonPage(
    graph: SessionGraph,
    id: String,
    global: Boolean,
    onBack: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val (session, state) = rememberSettingsSession(graph, measureLatency = false)
    val responsive = rememberResponsive()
    val bodyHaze = rememberHazeState()
    var movedTo by remember { mutableStateOf<String?>(null) }
    var change by remember { mutableStateOf<AddressChange?>(null) }
    var confirmingUninstall by remember { mutableStateOf(false) }
    val hidden = state.settings?.hiddenGlobalCatalogs.orEmpty()
    val disabled = state.settings?.disabledAddons.orEmpty()
    val views = remember(state.addons, hidden, disabled) { state.addons?.let { addonViews(it, hidden, disabled) } }
    val view = views?.let { all ->
        all.firstOrNull { it.entry.id == id && it.global == global }
            ?: movedTo?.let { url -> all.firstOrNull { !it.global && it.entry.transportUrl == url } }
    }
    val canMutate = state.pendingAction == null

    // Loaded and not there, with nothing being saved: uninstalled (here or
    // elsewhere), so there is nothing left to show. The one way back, so an
    // uninstall made here leaves exactly once.
    val gone = views != null && view == null && state.pendingAction == null
    LaunchedEffect(gone) { if (gone) onBack() }

    CompositionLocalProvider(LocalHazeState provides bodyHaze) {
        Box(modifier.fillMaxSize().background(HaloColors.Background)) {
            Box(Modifier.fillMaxSize().glassSource(bodyHaze), contentAlignment = Alignment.TopCenter) {
                LazyColumn(
                    modifier = Modifier
                        .fillMaxHeight()
                        .padding(start = responsive.contentInsetStart)
                        .then(
                            responsive.contentMaxWidth?.let { Modifier.widthIn(max = it).fillMaxWidth() }
                                ?: Modifier.fillMaxWidth(),
                        ),
                    contentPadding = PaddingValues(
                        start = HaloSpacing.Md,
                        end = HaloSpacing.Md,
                        bottom = responsive.bottomContentPadding,
                    ),
                ) {
                    item(key = "header") { ScreenHeader(title = view?.name ?: "Add-on", onBack = onBack) }
                    if (view == null) {
                        item(key = "state") {
                            if (state.addonsError) SettingsStateCard("Could not load this add-on.") else SettingsLoadingCard("Loading")
                        }
                        return@LazyColumn
                    }
                    if (change == null && !confirmingUninstall) {
                        state.mutationError?.let { message -> item(key = "error") { ErrorBanner(message) } }
                    }
                    item(key = "intro") { Intro(view) }
                    val homeRow = view.hasHomeSwitch && !view.turnedOff
                    if (view.canTurnOff || homeRow) {
                        item(key = "home") {
                            // On one for everyone it is only this viewer's Home.
                            val canSwitch = canMutate && view.homeSwitchMovable
                            SettingsCard {
                                if (view.canTurnOff) {
                                    SettingSwitchRow(
                                        label = "Use this add-on",
                                        detail = if (view.turnedOff) {
                                            "Off: Halo does not use it for you."
                                        } else {
                                            "Turn it off to stop its rows, sources and subtitles, for you only."
                                        },
                                        checked = !view.turnedOff,
                                        interactive = canMutate,
                                        busy = state.pendingAction == addonUsePending(view.entry.id),
                                        onChange = { session.toggleAddon(view.entry) },
                                    )
                                }
                                if (view.canTurnOff && homeRow) SettingsDivider()
                                if (homeRow) SettingSwitchRow(
                                    label = "Show on Home",
                                    detail = when {
                                        !view.homeSwitchMovable -> "The server keeps it off Home for everyone."
                                        view.global -> "Only on your Home: it stays installed for everyone."
                                        else -> "Its catalogs appear as rows on Home."
                                    },
                                    checked = view.catalogsOn,
                                    interactive = canSwitch,
                                    busy = state.pendingAction?.endsWith("catalogs-${view.entry.id}") == true,
                                    onChange = { session.toggleCatalogs(view.entry, view.ownership) },
                                )
                            }
                        }
                    }
                    item(key = "facts") { Facts(view) }
                    view.entry.manifest.description?.trim()?.takeIf { it.isNotEmpty() }?.let { description ->
                        item(key = "description-label") { SettingsGroupLabel("From its developer") }
                        item(key = "description") { Description(description) }
                    }
                    item(key = "settings-label") { SettingsGroupLabel("Settings") }
                    item(key = "settings") {
                        SettingsCard {
                            when {
                                view.global -> NoteRow("Add-ons for everyone are set up on the server.")
                                view.builtIn -> NoteRow("Built-in add-ons stay as they are.")
                                view.shadowed -> NoteRow("Not in use: also installed for everyone.")
                                else -> {
                                    if (view.configureUrl != null) {
                                        ActionRow("Configure", enabled = canMutate) {
                                            session.clearError()
                                            change = AddressChange.Configure
                                        }
                                    } else {
                                        NoteRow("This add-on has no settings page.")
                                    }
                                    SettingsDivider()
                                    ActionRow("Change its address", enabled = canMutate) {
                                        session.clearError()
                                        change = AddressChange.Replace
                                    }
                                }
                            }
                        }
                    }
                    // A shadowed copy can still be uninstalled: it is the viewer's own.
                    if (!view.global && !view.builtIn && view.entry.transportUrl != null) {
                        item(key = "uninstall") {
                            UninstallCard(view.name, enabled = canMutate) {
                                session.clearError()
                                confirmingUninstall = true
                            }
                        }
                    }
                }
            }

            ConfigureAddonSheet(
                view = view.takeIf { change != null },
                mode = change ?: AddressChange.Replace,
                busy = state.pendingAction?.startsWith("user-change-") == true,
                error = state.mutationError,
                onSave = { pasted ->
                    val shown = view ?: return@ConfigureAddonSheet
                    val link = addonLinkFromPaste(pasted)
                    session.replaceAddon(shown.entry, pasted) {
                        movedTo = link
                        change = null
                    }
                },
                onDismiss = {
                    change = null
                    session.clearError()
                },
                bottomClearance = responsive.floatingBarClearance,
            )
            ConfirmSheet(
                visible = confirmingUninstall && view != null,
                title = "Uninstall ${view?.name.orEmpty()}?",
                body = "Halo stops using it. To bring it back you need its address again.",
                confirmLabel = "Uninstall",
                icon = HaloIcons.Trash,
                onConfirm = {
                    val shown = view ?: return@ConfirmSheet
                    confirmingUninstall = false
                    session.removeAddon(shown.entry, shown.ownership)
                },
                onDismiss = { confirmingUninstall = false },
                bottomClearance = responsive.floatingBarClearance,
            )
        }
    }
}

@Composable
private fun Intro(view: AddonView) {
    Row(
        modifier = Modifier.fillMaxWidth().padding(bottom = HaloSpacing.Sm),
        horizontalArrangement = Arrangement.spacedBy(HaloSpacing.Md),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        AddonLogo(view.logo, 64.dp)
        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(6.dp)) {
            val line = listOfNotNull(
                "Version ${view.entry.manifest.version}",
                "Built in".takeIf { view.builtIn },
                "Set up on the server for everyone".takeIf { view.global },
            )
            Text(line.joinToString(" · "), color = HaloColors.TextMeta, fontSize = 13.sp)
            AddonKindChips(view.summary.kinds)
        }
    }
}

@Composable
private fun Facts(view: AddonView) {
    val rows = listOfNotNull(
        view.summary.forLine.takeIf { it.isNotEmpty() }?.let { "For" to it },
        view.summary.catalogNames.takeIf { it.isNotEmpty() }?.let { "Catalogs" to it.joinToString(", ") },
    )
    if (rows.isEmpty()) return
    Column {
        SettingsGroupLabel("What it adds")
        SettingsCard {
            rows.forEachIndexed { index, (label, value) ->
                Row(Modifier.fillMaxWidth().padding(horizontal = HaloSpacing.Md, vertical = 12.dp)) {
                    Text(label, color = HaloColors.TextMeta, fontSize = 14.sp, modifier = Modifier.widthIn(min = 84.dp))
                    Text(value, color = HaloColors.Text, fontSize = 14.sp, modifier = Modifier.weight(1f))
                }
                if (index != rows.lastIndex) SettingsDivider()
            }
        }
    }
}

@Composable
private fun Description(text: String) {
    var expanded by rememberSaveable(text) { mutableStateOf(false) }
    var folds by remember(text) { mutableStateOf(false) }
    SettingsCard {
        Column(Modifier.padding(HaloSpacing.Md)) {
            Text(
                text = text,
                style = HaloType.Body.copy(fontSize = 14.sp, lineHeight = 20.sp),
                color = HaloColors.TextMeta,
                maxLines = if (expanded) Int.MAX_VALUE else FoldedDescriptionLines,
                overflow = TextOverflow.Ellipsis,
                onTextLayout = { layout -> if (!expanded) folds = layout.hasVisualOverflow },
            )
            if (folds || expanded) {
                Text(
                    text = if (expanded) "Show less" else "Show more",
                    color = HaloColors.Accent,
                    fontSize = 13.5.sp,
                    fontWeight = FontWeight.SemiBold,
                    modifier = Modifier
                        .padding(top = HaloSpacing.Sm)
                        .clickable(role = Role.Button) { expanded = !expanded },
                )
            }
        }
    }
}

@Composable
private fun NoteRow(text: String) {
    Text(
        text = text,
        color = HaloColors.TextDim,
        fontSize = 14.sp,
        modifier = Modifier.fillMaxWidth().padding(horizontal = HaloSpacing.Md, vertical = 13.dp),
    )
}

@Composable
private fun ActionRow(label: String, enabled: Boolean, onClick: () -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clickable(enabled = enabled, role = Role.Button, onClick = onClick)
            .padding(horizontal = HaloSpacing.Md, vertical = 13.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(label, color = if (enabled) HaloColors.Text else HaloColors.TextDim, fontSize = 15.sp, modifier = Modifier.weight(1f))
        Icon(
            imageVector = HaloIcons.ChevronLeft,
            contentDescription = null,
            tint = HaloColors.TextDim,
            modifier = Modifier.size(18.dp).rotate(180f),
        )
    }
}

private val DangerShape = RoundedCornerShape(HaloRadius.Lg)

/** Uninstalling, apart from the rest and in red, as every destructive control is. */
@Composable
private fun UninstallCard(name: String, enabled: Boolean, onClick: () -> Unit) {
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .padding(top = HaloSpacing.Lg)
            .clip(DangerShape)
            .background(HaloColors.Danger.copy(alpha = 0.08f))
            .border(1.dp, HaloColors.Danger.copy(alpha = 0.3f), DangerShape)
            .padding(HaloSpacing.Md),
        verticalArrangement = Arrangement.spacedBy(HaloSpacing.Xs),
    ) {
        Text("Uninstall $name", color = HaloColors.Danger, fontSize = 15.sp, fontWeight = FontWeight.SemiBold)
        Text(
            "Halo stops using it. To bring it back you need its address again.",
            color = HaloColors.TextMeta,
            fontSize = 13.sp,
        )
        Spacer(Modifier.height(HaloSpacing.Xs))
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .height(44.dp)
                .clip(RoundedCornerShape(HaloRadius.Md + 2.dp))
                .background(HaloColors.Danger.copy(alpha = if (enabled) 0.14f else 0.06f))
                .border(1.dp, HaloColors.Danger.copy(alpha = 0.42f), RoundedCornerShape(HaloRadius.Md + 2.dp))
                .clickable(enabled = enabled, role = Role.Button, onClick = onClick),
            contentAlignment = Alignment.Center,
        ) {
            Text("Uninstall", color = HaloColors.Danger, fontSize = 15.sp, fontWeight = FontWeight.SemiBold)
        }
    }
}
