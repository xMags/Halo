package com.lastprojects.halo.tv.settings

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import com.lastprojects.halo.SessionGraph
import com.lastprojects.halo.api.AddonEntry
import com.lastprojects.halo.api.alwaysOn
import com.lastprojects.halo.api.isTurnedOff
import com.lastprojects.halo.screens.AddonOwnership
import com.lastprojects.halo.screens.rememberSettingsSession
import com.lastprojects.halo.tv.kit.TvConfirmDialog
import com.lastprojects.halo.tv.kit.TvMetrics
import com.lastprojects.halo.tv.kit.TvRowSurface
import com.lastprojects.halo.tv.kit.TvSidePanel
import com.lastprojects.halo.tv.kit.TvType
import com.lastprojects.halo.ui.HaloColors

/** An add-on whose panel is open, and whether this viewer may remove it. */
private data class OpenAddon(val entry: AddonEntry, val ownership: AddonOwnership, val removable: Boolean)

/**
 * Add-ons on a TV, a page of its own on the rail: adding one by its address,
 * the viewer's own and the server's, each opening a side panel to turn it
 * off, hide its catalogs, reorder or remove it. The rules are the phone's,
 * through the shared settings session.
 */
@Composable
internal fun TvAddonsScreen(graph: SessionGraph) {
    val (session, state) = rememberSettingsSession(graph)
    var open by remember { mutableStateOf<OpenAddon?>(null) }
    var askRemove by remember { mutableStateOf<OpenAddon?>(null) }

    Box(Modifier.fillMaxSize().background(HaloColors.Background)) {
        LazyColumn(
            Modifier.fillMaxSize(),
            verticalArrangement = Arrangement.spacedBy(10.dp),
            contentPadding = PaddingValues(
                start = PageStart,
                end = TvMetrics.SideMargin,
                top = TvMetrics.VerticalMargin + 8.dp,
                bottom = 40.dp,
            ),
        ) {
            item(key = "title") {
                Column(Modifier.fillMaxWidth().padding(bottom = 16.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    Text("Add-ons", style = TvType.Hero)
                    Text("Where Halo finds titles, streams and subtitles.", style = TvType.Meta)
                }
            }
            state.mutationError?.let { error -> item(key = "error") { ErrorLine(error) } }
            addonsPane(
                state = state,
                session = session,
                onOpenAddon = { entry, ownership, removable -> open = OpenAddon(entry, ownership, removable) },
            )
        }

        open?.let { current ->
            AddonPanel(
                entry = current.entry,
                ownership = current.ownership,
                catalogsHidden = current.entry.hideCatalogs ||
                    (current.ownership == AddonOwnership.Global && current.entry.id in state.settings?.hiddenGlobalCatalogs.orEmpty()),
                // A personal copy the server's stands in for is not in use either way.
                canTurnOff = !current.entry.manifest.alwaysOn && !current.entry.providedGlobally,
                turnedOff = isTurnedOff(current.entry.id, current.entry.manifest, state.settings?.disabledAddons.orEmpty()),
                busy = state.pendingAction != null,
                removable = current.removable,
                position = state.addons?.let { addons ->
                    val list = if (current.ownership == AddonOwnership.User) addons.user else addons.global
                    list.indexOfFirst { it.id == current.entry.id }.takeIf { it >= 0 }?.let { it to list.size }
                },
                onMove = { earlier -> session.moveAddon(current.entry, current.ownership, earlier) },
                onToggleCatalogs = {
                    open = null
                    session.toggleCatalogs(current.entry, current.ownership)
                },
                onToggleUse = {
                    open = null
                    session.toggleAddon(current.entry)
                },
                onRemove = {
                    open = null
                    askRemove = current
                },
                onDismiss = { open = null },
            )
        }

        askRemove?.let { removing ->
            TvConfirmDialog(
                title = "Remove ${removing.entry.manifest.name}?",
                message = "This removes it from your account on every device.",
                confirmLabel = "Remove",
                destructive = true,
                onConfirm = {
                    askRemove = null
                    session.removeAddon(removing.entry, removing.ownership)
                },
                onDismiss = { askRemove = null },
            )
        }
    }
}

/** The page is centred in the space beside the rail: the same margin on its left as on its right. */
private val PageStart = TvMetrics.RailWidth + TvMetrics.SideMargin

@Composable
private fun AddonPanel(
    entry: AddonEntry,
    ownership: AddonOwnership,
    /** Its catalogs are off Home: by its entry or, for one for everyone, by the viewer. */
    catalogsHidden: Boolean,
    /** It has an on/off switch: not Cinemeta or OpenSubtitles. */
    canTurnOff: Boolean,
    /** The viewer turned it off: Halo does not use it for them. */
    turnedOff: Boolean,
    /** A change is saving; presses wait for it. */
    busy: Boolean,
    removable: Boolean,
    /** Where it stands in its list and how long that list is; null while unknown. */
    position: Pair<Int, Int>?,
    onMove: (earlier: Boolean) -> Unit,
    onToggleCatalogs: () -> Unit,
    onToggleUse: () -> Unit,
    onRemove: () -> Unit,
    onDismiss: () -> Unit,
) {
    TvSidePanel(
        title = entry.manifest.name,
        subtitle = if (ownership == AddonOwnership.Global) "For everyone on this server" else "Yours",
        onDismiss = onDismiss,
    ) {
        // The rows stay while a change saves, so the one in focus keeps it;
        // presses then wait for the save instead of piling up.
        fun whenIdle(action: () -> Unit): () -> Unit = { if (!busy) action() }
        // For this viewer only, on any add-on but the two Halo needs.
        if (canTurnOff) {
            TvRowSurface(
                title = if (turnedOff) "Turn on" else "Turn off",
                hint = if (turnedOff) "Off: Halo does not use it for you" else "Stops its rows, sources and subtitles, for you only",
                onClick = whenIdle(onToggleUse),
            )
        }
        if (ownership == AddonOwnership.Global) {
            // Managed on the server: the viewer can only change it for themselves.
            if (turnedOff) return@TvSidePanel
            if (entry.hideCatalogs) {
                Text("The server keeps it off Home for everyone.", style = TvType.Body)
            } else {
                TvRowSurface(
                    title = if (catalogsHidden) "Show its catalogs on Home" else "Hide its catalogs on Home",
                    hint = "Only on your Home: it stays installed for everyone",
                    onClick = whenIdle(onToggleCatalogs),
                )
            }
            return@TvSidePanel
        }
        if (!turnedOff) {
            TvRowSurface(
                title = if (catalogsHidden) "Show its catalogs on Home" else "Hide its catalogs on Home",
                onClick = whenIdle(onToggleCatalogs),
            )
        }
        // Order is priority: earlier addons are asked first. The panel stays
        // open, so several presses walk an addon up or down the list. Both
        // rows always show (a row vanishing under focus would drop it); at an
        // end the row says so.
        position?.let { (index, size) ->
            if (size > 1) {
                TvRowSurface(
                    title = "Move up",
                    hint = if (index == 0) "Already asked first" else "Asked before the addon above it",
                    titleColor = if (index == 0) HaloColors.TextDim else HaloColors.Text,
                    onClick = whenIdle { if (index > 0) onMove(true) },
                )
                TvRowSurface(
                    title = "Move down",
                    hint = if (index == size - 1) "Already asked last" else "Asked after the addon below it",
                    titleColor = if (index == size - 1) HaloColors.TextDim else HaloColors.Text,
                    onClick = whenIdle { if (index < size - 1) onMove(false) },
                )
            }
            Text(
                if (busy) "Saving…" else "Position ${index + 1} of $size",
                style = TvType.Caption,
                modifier = Modifier.padding(start = 4.dp),
            )
        }
        if (removable) {
            TvRowSurface(title = "Remove addon", titleColor = HaloColors.Danger, onClick = whenIdle(onRemove))
        }
    }
}
