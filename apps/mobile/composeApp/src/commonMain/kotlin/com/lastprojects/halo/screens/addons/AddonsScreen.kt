package com.lastprojects.halo.screens.addons

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.lastprojects.halo.SessionGraph
import com.lastprojects.halo.screens.AddonOwnership
import com.lastprojects.halo.screens.ErrorBanner
import com.lastprojects.halo.screens.ScreenHeader
import com.lastprojects.halo.screens.spanListPadding
import com.lastprojects.halo.screens.SettingsCard
import com.lastprojects.halo.screens.SettingsDivider
import com.lastprojects.halo.screens.SettingsGroupLabel
import com.lastprojects.halo.screens.SettingsLoadingCard
import com.lastprojects.halo.screens.SettingsStateCard
import com.lastprojects.halo.screens.rememberSettingsSession
import com.lastprojects.halo.ui.HaloColors
import com.lastprojects.halo.ui.HaloIcons
import com.lastprojects.halo.ui.HaloRadius
import com.lastprojects.halo.ui.HaloSpacing
import com.lastprojects.halo.screens.HaloSwitch
import com.lastprojects.halo.ui.LocalHazeState
import com.lastprojects.halo.ui.glassSource
import com.lastprojects.halo.ui.rememberResponsive
import dev.chrisbanes.haze.rememberHazeState

/** Past this many add-ons the page offers a search field; fewer fit on a screen or two. */
private const val SearchFromCount = 7

private val PillShape = RoundedCornerShape(HaloRadius.Md + 2.dp)

/**
 * The viewer's add-ons, reached from Settings: their own and the server's for
 * everyone, each with what it adds, whether its catalogs are on Home, and a
 * page of its own. Adding one shows what it adds before it is installed.
 */
@Composable
internal fun AddonsScreen(
    graph: SessionGraph,
    /** Null where Add-ons is a destination of its own (the navigation rail's), with nowhere to go back to. */
    onBack: (() -> Unit)?,
    onOpenAddon: (id: String, global: Boolean) -> Unit,
    modifier: Modifier = Modifier,
) {
    val (session, state) = rememberSettingsSession(graph, measureLatency = false)
    val scope = rememberCoroutineScope()
    val previewer = remember(graph, scope) { AddonPreviewer(graph.addonPreviews, scope) }
    val responsive = rememberResponsive()
    val bodyHaze = rememberHazeState()
    var adding by remember { mutableStateOf(false) }
    var query by remember { mutableStateOf("") }
    val views = remember(state.addons) { state.addons?.let(::addonViews) }
    val isAdmin = state.account?.isAdmin == true
    val canMutate = state.pendingAction == null

    val closeAdding = {
        adding = false
        previewer.reset()
        session.clearError()
    }

    CompositionLocalProvider(LocalHazeState provides bodyHaze) {
        Box(modifier.fillMaxSize().background(HaloColors.Background)) {
            Box(Modifier.fillMaxSize().glassSource(bodyHaze), contentAlignment = Alignment.TopCenter) {
                // As wide as the content area, with the rows held to the reading
                // column by padding, so the header can start at the screen's margin.
                val side = HaloSpacing.Md + responsive.readingColumnIndent
                LazyColumn(
                    modifier = Modifier
                        .fillMaxHeight()
                        .padding(start = responsive.contentInsetStart)
                        .fillMaxWidth(),
                    contentPadding = PaddingValues(
                        start = side,
                        end = side,
                        bottom = responsive.bottomContentPadding,
                    ),
                ) {
                    item(key = "header") {
                        ScreenHeader(
                            title = "Add-ons",
                            subtitle = views?.let(::countsLine),
                            onBack = onBack,
                            modifier = Modifier.spanListPadding(side).padding(horizontal = responsive.gutter),
                        )
                    }
                    if (!adding) {
                        state.mutationError?.let { message -> item(key = "error") { ErrorBanner(message) } }
                    }
                    item(key = "add") {
                        AddButton(enabled = views != null && canMutate) {
                            session.clearError()
                            previewer.reset()
                            adding = true
                        }
                    }
                    when {
                        views == null && state.addonsError -> item(key = "failed") {
                            SettingsStateCard("Could not load your add-ons.")
                        }
                        views == null -> item(key = "loading") { SettingsLoadingCard("Loading add-ons") }
                        else -> {
                            if (views.size >= SearchFromCount) {
                                item(key = "search") { FindField(query) { query = it } }
                            }
                            val shown = views.filter { it.matches(query) }
                            val own = shown.filter { !it.global }
                            val global = shown.filter { it.global }
                            if (shown.isEmpty() && query.isNotBlank()) {
                                item(key = "none") { SettingsStateCard("No add-on matches \"${query.trim()}\".") }
                            }
                            if (own.isNotEmpty() || query.isBlank()) {
                                item(key = "own-label") { SettingsGroupLabel("Yours") }
                                item(key = "own") {
                                    if (own.isEmpty()) {
                                        SettingsStateCard("You haven't added any add-ons yet.")
                                    } else {
                                        AddonGroup(own, isAdmin, state.pendingAction, canMutate, session::toggleCatalogs, onOpenAddon)
                                    }
                                }
                            }
                            if (global.isNotEmpty()) {
                                item(key = "global-label") { SettingsGroupLabel("For everyone") }
                                item(key = "global") {
                                    AddonGroup(global, isAdmin, state.pendingAction, canMutate, session::toggleCatalogs, onOpenAddon)
                                }
                            }
                        }
                    }
                }
            }

            AddAddonSheet(
                visible = adding,
                previewer = previewer,
                onPreview = { pasted ->
                    session.clearError()
                    previewer.preview(pasted, state.addons)
                },
                busy = state.pendingAction == "user-add" || state.pendingAction == "global-add",
                error = state.mutationError,
                canInstallForEveryone = isAdmin,
                onInstall = { url, forEveryone ->
                    session.installAddon(
                        url = url,
                        ownership = if (forEveryone) AddonOwnership.Global else AddonOwnership.User,
                        onInstalled = closeAdding,
                    )
                },
                onDismiss = closeAdding,
                bottomClearance = responsive.floatingBarClearance,
            )
        }
    }
}

/** Settings' summary of the add-ons page: "5 installed · 3 on Home". */
internal fun addonCountsLine(addons: com.lastprojects.halo.api.AddonsResponse): String {
    val views = addonViews(addons)
    return "${views.size} installed · ${views.count { it.showingOnHome }} on Home"
}

/** "5 installed · 3 showing on Home". */
private fun countsLine(views: List<AddonView>): String {
    val onHome = views.count { it.showingOnHome }
    return "${views.size} installed · $onHome showing on Home"
}

private fun AddonView.matches(query: String): Boolean {
    val wanted = query.trim()
    if (wanted.isEmpty()) return true
    return name.contains(wanted, ignoreCase = true) ||
        summary.catalogNames.any { it.contains(wanted, ignoreCase = true) }
}

@Composable
private fun AddonGroup(
    views: List<AddonView>,
    isAdmin: Boolean,
    pendingAction: String?,
    canMutate: Boolean,
    onToggleCatalogs: (com.lastprojects.halo.api.AddonEntry, AddonOwnership) -> Unit,
    onOpenAddon: (String, Boolean) -> Unit,
) {
    SettingsCard {
        views.forEachIndexed { index, view ->
            AddonListRow(
                view = view,
                // Global add-ons are switched on the server, by an admin.
                canSwitch = canMutate && (!view.global || isAdmin),
                busy = pendingAction?.endsWith("catalogs-${view.entry.id}") == true,
                onToggleCatalogs = { onToggleCatalogs(view.entry, view.ownership) },
                onOpen = { onOpenAddon(view.entry.id, view.global) },
            )
            if (index != views.lastIndex) SettingsDivider()
        }
    }
}

@Composable
private fun AddonListRow(
    view: AddonView,
    canSwitch: Boolean,
    busy: Boolean,
    onToggleCatalogs: () -> Unit,
    onOpen: () -> Unit,
) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clickable(role = Role.Button, onClick = onOpen)
            .padding(horizontal = HaloSpacing.Md, vertical = HaloSpacing.Md - 2.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(HaloSpacing.Md - 2.dp),
    ) {
        AddonLogo(view.logo, 42.dp)
        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(3.dp)) {
            Row(verticalAlignment = Alignment.Bottom, horizontalArrangement = Arrangement.spacedBy(HaloSpacing.Xs + 2.dp)) {
                Text(
                    text = view.name,
                    color = if (view.shadowed) HaloColors.TextDim else HaloColors.Text,
                    fontSize = 15.sp,
                    fontWeight = FontWeight.SemiBold,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f, fill = false),
                )
                Text("v${view.entry.manifest.version}", color = HaloColors.TextDim, fontSize = 12.sp, maxLines = 1)
            }
            if (view.subLine.isNotEmpty()) {
                Text(view.subLine, color = HaloColors.TextMeta, fontSize = 12.5.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
            }
            AddonKindChips(view.summary.kinds, Modifier.padding(top = 3.dp))
        }
        if (busy) {
            RowSpinner()
        } else if (view.hasHomeSwitch) {
            HaloSwitch(
                checked = !view.entry.hideCatalogs,
                enabled = canSwitch,
                contentDescription = "Show ${view.name} on Home",
                onCheckedChange = { onToggleCatalogs() },
            )
        } else {
            Icon(
                imageVector = HaloIcons.ChevronLeft,
                contentDescription = null,
                tint = HaloColors.TextDim,
                modifier = Modifier.size(20.dp).rotate(180f),
            )
        }
    }
}

@Composable
private fun AddButton(enabled: Boolean, onClick: () -> Unit) {
    Box(
        modifier = Modifier
            .fillMaxWidth()
            .padding(bottom = HaloSpacing.Xs)
            .height(46.dp)
            .clip(PillShape)
            .background(if (enabled) HaloColors.Accent else HaloColors.Accent.copy(alpha = 0.45f))
            .clickable(enabled = enabled, role = Role.Button, onClick = onClick),
        contentAlignment = Alignment.Center,
    ) {
        Text("Add an add-on", color = HaloColors.OnAccent, fontSize = 15.sp, fontWeight = FontWeight.SemiBold)
    }
}

@Composable
private fun FindField(value: String, onValueChange: (String) -> Unit) {
    BasicTextField(
        value = value,
        onValueChange = onValueChange,
        singleLine = true,
        textStyle = TextStyle(color = HaloColors.Text, fontSize = 14.sp),
        cursorBrush = SolidColor(HaloColors.Accent),
        keyboardOptions = KeyboardOptions(imeAction = ImeAction.Search),
        modifier = Modifier
            .fillMaxWidth()
            .padding(top = HaloSpacing.Sm)
            .clip(PillShape)
            .background(HaloColors.InputFill)
            .border(1.dp, HaloColors.InputEdge, PillShape)
            .semantics { contentDescription = "Find an add-on" }
            .padding(horizontal = 12.dp, vertical = 11.dp),
        decorationBox = { input ->
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(HaloSpacing.Sm)) {
                Icon(HaloIcons.Search, contentDescription = null, tint = HaloColors.TextDim, modifier = Modifier.size(18.dp))
                Box(Modifier.weight(1f)) {
                    if (value.isEmpty()) Text("Find an add-on", color = HaloColors.TextDim, fontSize = 14.sp)
                    input()
                }
            }
        },
    )
}
