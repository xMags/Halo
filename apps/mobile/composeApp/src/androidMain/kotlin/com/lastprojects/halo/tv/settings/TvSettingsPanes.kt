package com.lastprojects.halo.tv.settings

import android.content.Context
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyListScope
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.launch
import com.lastprojects.halo.SessionGraph
import com.lastprojects.halo.api.AddonEntry
import com.lastprojects.halo.device.DefaultAddonUrls
import com.lastprojects.halo.people.TmdbKeyStatus
import com.lastprojects.halo.screens.AccountAvatar
import com.lastprojects.halo.api.isTurnedOff
import com.lastprojects.halo.screens.AddonOwnership
import com.lastprojects.halo.screens.PlayMeterTrack
import com.lastprojects.halo.screens.SettingsLanguageKind
import com.lastprojects.halo.screens.SettingsSession
import com.lastprojects.halo.screens.SettingsUiState
import com.lastprojects.halo.screens.TmdbGetKeyUrl
import com.lastprojects.halo.screens.TmdbRefusedLaterText
import com.lastprojects.halo.screens.TmdbWorkingText
import com.lastprojects.halo.screens.accountDisplayName
import com.lastprojects.halo.screens.addonsNotMovedMessage
import com.lastprojects.halo.screens.tmdbProblemOf
import com.lastprojects.halo.tv.kit.TvButton
import com.lastprojects.halo.tv.kit.TvButtonStyle
import com.lastprojects.halo.tv.kit.TvChoiceRow
import com.lastprojects.halo.tv.kit.TvHaloMark
import com.lastprojects.halo.tv.kit.TvRowSurface
import com.lastprojects.halo.tv.kit.TvSwitchRow
import com.lastprojects.halo.tv.kit.TvTextField
import com.lastprojects.halo.tv.kit.TvType
import com.lastprojects.halo.tv.player.SurroundSound
import com.lastprojects.halo.tv.player.TvPlaybackPreferences
import com.lastprojects.halo.tv.signin.TvQrCode
import com.lastprojects.halo.ui.HaloAsyncImage
import com.lastprojects.halo.ui.HaloColors
import com.lastprojects.halo.ui.HaloIcons
import com.lastprojects.halo.ui.languageLabel

/** A pane's name, and a line on what it holds. */
@Composable
private fun PaneTitle(text: String, description: String? = null) {
    Column(Modifier.padding(bottom = 10.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
        Text(text, style = TvType.Title)
        if (description != null) Text(description, style = TvType.Meta)
    }
}

/** A small label over a group of rows within a pane. */
@Composable
private fun GroupLabel(text: String) {
    Text(text.uppercase(), style = TvType.Overline, modifier = Modifier.padding(top = 18.dp, bottom = 2.dp))
}

/** A rounded panel that holds a pane's summary: who is signed in, what this app is. */
@Composable
private fun SummaryCard(content: @Composable RowScope.() -> Unit) {
    Row(
        Modifier
            .fillMaxWidth()
            .background(HaloColors.Surface, RoundedCornerShape(18.dp))
            .padding(horizontal = 24.dp, vertical = 20.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(20.dp),
        content = content,
    )
}

/** A coloured dot and a short state, such as "Connected · 58 ms". */
@Composable
private fun StatusLine(text: String, ok: Boolean) {
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        Box(Modifier.size(8.dp).background(if (ok) HaloColors.Success else HaloColors.TextDim, CircleShape))
        Text(text, style = TvType.Meta.copy(color = if (ok) HaloColors.Text else HaloColors.TextDim))
    }
}

internal fun LazyListScope.accountPane(
    graph: SessionGraph,
    state: SettingsUiState,
    onSignOut: () -> Unit,
    onSignIn: () -> Unit,
) {
    item(key = "account-title") { PaneTitle("Account", "Who this TV is signed in as.") }
    if (!state.signedIn) {
        item(key = "account-device") {
            Text(
                "Your library, history and addons are kept on this TV. Sign in to sync them with your other screens.",
                style = TvType.Body,
            )
        }
        item(key = "account-sign-in") { TvButton("Sign in", onClick = onSignIn, style = TvButtonStyle.Primary) }
        item(key = "tmdb") { TmdbKeyPane(graph) }
        return
    }
    val account = state.account
    item(key = "account-card") {
        val connected = state.account != null || state.addons != null || state.settings != null
        SummaryCard {
            AccountAvatar(graph, onClick = null, size = 72.dp)
            Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                Text(account?.let { accountDisplayName(it.username) } ?: "…", style = TvType.Title, maxLines = 1)
                Text("Signed in as ${account?.username ?: "…"}", style = TvType.Meta, maxLines = 1)
                StatusLine(
                    text = if (connected) listOfNotNull("Connected", state.latencyMillis?.let { "$it ms" }).joinToString(" · ") else "Connecting…",
                    ok = connected,
                )
            }
        }
    }
    state.playMeter?.let { meter ->
        item(key = "account-plays") {
            SummaryCard {
                Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    Text(meter.text, style = TvType.Label)
                    if (meter.detail.isNotEmpty()) Text(meter.detail, style = TvType.Meta)
                }
                PlayMeterTrack(meter)
            }
        }
    }
    item(key = "account-sign-out") {
        TvButton("Sign out", onClick = onSignOut, style = TvButtonStyle.Danger, modifier = Modifier.padding(top = 12.dp))
    }
}

/**
 * Without an account: people search with the viewer's own TMDB key, typed
 * with the remote. A TV has no browser, so the page to get a key is a QR code
 * for the phone.
 */
@Composable
private fun TmdbKeyPane(graph: SessionGraph) {
    val scope = rememberCoroutineScope()
    val status by graph.tmdbKeys.status.collectAsState()
    var text by remember { mutableStateOf("") }
    var busy by remember { mutableStateOf(false) }
    var message by remember { mutableStateOf<Pair<Boolean, String>?>(null) }
    val shown = message ?: if (status == TmdbKeyStatus.Refused) false to TmdbRefusedLaterText else null

    Column(Modifier.padding(top = 20.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        Text("People search", style = TvType.Title)
        Row(horizontalArrangement = Arrangement.spacedBy(24.dp), verticalAlignment = Alignment.CenterVertically) {
            Text(
                "Find actors, directors and writers with your own free TMDB key. Scan the code to get one on your phone.",
                style = TvType.Body,
                modifier = Modifier.weight(1f),
            )
            TvQrCode(TmdbGetKeyUrl, size = 140.dp)
        }
        if (status == TmdbKeyStatus.Working) {
            Text(TmdbWorkingText, style = TvType.Body.copy(color = HaloColors.Success))
            TvButton(
                "Remove key",
                style = TvButtonStyle.Danger,
                onClick = {
                    message = null
                    runCatching { graph.tmdbKeys.remove() }.onFailure { message = false to "Halo couldn't remove the key from this TV." }
                },
            )
        } else {
            TvTextField(
                value = text,
                onValueChange = { text = it },
                label = "TMDB key",
                placeholder = "API key or read access token",
                keyboardType = KeyboardType.Ascii,
                imeAction = ImeAction.Done,
                onSubmit = {
                    if (busy || text.isBlank()) return@TvTextField
                    busy = true
                    scope.launch {
                        val problem = tmdbProblemOf(graph.saveTmdbKey(text))
                        busy = false
                        if (problem == null) {
                            text = ""
                            message = true to TmdbWorkingText
                        } else {
                            message = false to problem
                        }
                    }
                },
            )
        }
        shown?.let { (ok, line) -> Text(line, style = TvType.Body.copy(color = if (ok) HaloColors.Success else HaloColors.Danger)) }
        Text("This product uses the TMDB API but is not endorsed or certified by TMDB.", style = TvType.Caption)
    }
}

internal fun LazyListScope.addonsPane(
    state: SettingsUiState,
    session: SettingsSession,
    onOpenAddon: (AddonEntry, AddonOwnership, Boolean) -> Unit,
    /** A line under the address field, such as an easier way to type it. */
    fieldHint: String? = null,
) {
    if (state.addonsNotMoved.isNotEmpty()) item(key = "not-moved") { ErrorLine(addonsNotMovedMessage(state.addonsNotMoved)) }
    val addons = state.addons
    if (addons == null) {
        item(key = "addons-state") {
            Text(if (state.addonsError) "Could not load your add-ons." else "Loading add-ons…", style = TvType.Body)
        }
        return
    }
    val canMutate = state.pendingAction == null
    item(key = "add-user") {
        AddAddonRow(
            label = "Add an add-on",
            value = session.userAddonUrl,
            busy = state.pendingAction == "user-add",
            enabled = canMutate,
            onValueChange = { session.userAddonUrl = it },
            onAdd = { session.addAddon() },
        )
    }
    fieldHint?.let { hint -> item(key = "add-hint") { Text(hint, style = TvType.Caption) } }
    item(key = "user-label") { GroupLabel("Yours") }
    if (addons.user.isEmpty()) item(key = "no-user") { Text("No add-ons of your own yet.", style = TvType.Body) }
    val disabled = state.settings?.disabledAddons.orEmpty()
    addons.user.forEach { addon ->
        item(key = "user/${addon.id}") {
            AddonRow(
                addon = addon,
                turnedOff = !addon.providedGlobally && isTurnedOff(addon.id, addon.manifest, disabled),
                catalogsHidden = addon.hideCatalogs,
                busy = state.pendingAction?.endsWith(addon.id) == true,
                // The built-in addons are what Halo needs to browse at all.
                onOpen = { onOpenAddon(addon, AddonOwnership.User, addon.transportUrl !in DefaultAddonUrls) },
            )
        }
    }
    if (addons.global.isEmpty()) return
    item(key = "global-title") { GroupLabel("For everyone") }
    val hidden = state.settings?.hiddenGlobalCatalogs.orEmpty()
    addons.global.forEach { addon ->
        item(key = "global/${addon.id}") {
            // Addons for everyone are managed on the server, never removed from an app;
            // the viewer can turn one off, or take it off their Home, for themselves.
            AddonRow(
                addon = addon,
                turnedOff = isTurnedOff(addon.id, addon.manifest, disabled),
                catalogsHidden = addon.hideCatalogs || addon.id in hidden,
                busy = state.pendingAction?.endsWith(addon.id) == true,
                onOpen = { onOpenAddon(addon, AddonOwnership.Global, false) },
            )
        }
    }
}

@Composable
private fun AddAddonRow(
    label: String,
    value: String,
    busy: Boolean,
    enabled: Boolean,
    onValueChange: (String) -> Unit,
    onAdd: () -> Unit,
) {
    Row(horizontalArrangement = Arrangement.spacedBy(12.dp), verticalAlignment = Alignment.Bottom) {
        TvTextField(
            value = value,
            onValueChange = onValueChange,
            label = label,
            placeholder = "https://…/manifest.json",
            keyboardType = KeyboardType.Uri,
            imeAction = ImeAction.Done,
            onSubmit = onAdd,
            modifier = Modifier.weight(1f),
        )
        // Level with the middle of the field, which is taller than a button.
        TvButton(
            if (busy) "Adding…" else "Add",
            onClick = onAdd,
            enabled = enabled && value.isNotBlank(),
            modifier = Modifier.padding(bottom = 4.dp),
        )
    }
}

@Composable
private fun AddonRow(addon: AddonEntry, turnedOff: Boolean, catalogsHidden: Boolean, busy: Boolean, onOpen: () -> Unit) {
    TvRowSurface(
        title = addon.manifest.name,
        hint = when {
            busy -> "Saving…"
            turnedOff -> "Turned off"
            catalogsHidden -> "Catalogs hidden on Home"
            else -> "v${addon.manifest.version}"
        },
        onClick = onOpen,
        leading = { AddonLogo(addon.manifest.logo) },
    )
}

/** An addon's own logo, or a puzzle piece for one that has none or whose logo fails. */
@Composable
private fun AddonLogo(url: String?) {
    val glyph: @Composable BoxScope.() -> Unit = {
        Icon(HaloIcons.Addons, contentDescription = null, tint = HaloColors.TextDim, modifier = Modifier.align(Alignment.Center).size(20.dp))
    }
    HaloAsyncImage(
        url = url,
        contentDescription = null,
        modifier = Modifier.size(36.dp).clip(RoundedCornerShape(8.dp)),
        contentScale = ContentScale.Fit,
        failure = glyph,
    )
}

internal fun LazyListScope.homePane(state: SettingsUiState, choices: List<String>, onOpen: () -> Unit) {
    item(key = "home-title") { PaneTitle("Home", "What the rows on Home show.") }
    item(key = "language-rows") {
        TvChoiceRow(
            title = "Language rows",
            value = state.settings?.catalogLanguage?.takeIf { it in choices } ?: "Addon default",
            hint = "Rows such as TMDB's Language row show titles in this language.",
            onClick = onOpen,
        )
    }
}

internal fun LazyListScope.playbackPane(
    state: SettingsUiState,
    preferences: TvPlaybackPreferences,
    onOpenLanguage: (SettingsLanguageKind) -> Unit,
    onAutoplay: (Boolean) -> Unit,
    onOpenSurround: () -> Unit,
) {
    item(key = "playback-title") { PaneTitle("Playback", "How videos start, sound and look.") }
    val settings = state.settings
    item(key = "everywhere") { GroupLabel("On all your screens") }
    item(key = "audio-language") {
        TvChoiceRow(
            title = "Default audio language",
            value = settings?.preferredAudioLang?.let(::languageLabel) ?: "Auto (first track)",
            onClick = { onOpenLanguage(SettingsLanguageKind.Audio) },
        )
    }
    item(key = "subtitle-language") {
        TvChoiceRow(
            title = "Default subtitles",
            value = settings?.preferredSubtitleLang?.let(::languageLabel) ?: "Off",
            onClick = { onOpenLanguage(SettingsLanguageKind.Subtitles) },
        )
    }
    item(key = "autoplay") {
        TvSwitchRow(
            title = "Play the next episode automatically",
            checked = settings?.autoplayNextEpisode ?: true,
            onCheckedChange = onAutoplay,
        )
    }
    item(key = "tv-only") { GroupLabel("On this TV only") }
    item(key = "resume") {
        TvSwitchRow(
            title = "Resume where I left off",
            hint = "Off: every video starts from the beginning.",
            checked = preferences.resumePlayback,
            onCheckedChange = preferences::updateResumePlayback,
        )
    }
    item(key = "frame-rate") {
        TvSwitchRow(
            title = "Match frame rate",
            hint = "Switch the TV to the video's own rate for smooth motion.",
            checked = preferences.matchFrameRate,
            onCheckedChange = preferences::updateMatchFrameRate,
        )
    }
    item(key = "quality-badge") {
        TvSwitchRow(
            title = "Quality badge",
            hint = "Shows 4K, HDR and the like in the corner while a video plays.",
            checked = preferences.qualityBadge,
            onCheckedChange = preferences::updateQualityBadge,
        )
    }
    item(key = "surround") {
        TvChoiceRow(
            title = "Surround sound",
            value = if (preferences.surroundSound == SurroundSound.Auto) "Auto" else "Off",
            hint = "Auto sends Dolby and DTS to a receiver that plays them.",
            onClick = onOpenSurround,
        )
    }
    item(key = "hardware-decoding") {
        TvSwitchRow(
            title = "Hardware decoding",
            // The player is built when Halo starts, so a change waits for that.
            hint = if (preferences.hardwareDecoding != preferences.hardwareDecodingAtStart) {
                "Takes effect the next time Halo starts."
            } else {
                "Turn off only if videos stutter or show a green or black picture."
            },
            checked = preferences.hardwareDecoding,
            onCheckedChange = preferences::updateHardwareDecoding,
        )
    }
    item(key = "second-player") {
        TvSwitchRow(
            title = "Second player",
            hint = "Plays Dolby Vision and Dolby sound this TV's main player cannot. Turn off if a video will not play.",
            checked = preferences.secondPlayer,
            onCheckedChange = preferences::updateSecondPlayer,
        )
    }
}

internal fun LazyListScope.aboutPane() {
    item(key = "about-title") { PaneTitle("About", "This app, its version and licence.") }
    item(key = "about-card") {
        val context = LocalContext.current
        SummaryCard {
            TvHaloMark(56.dp)
            Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
                Text("Halo", style = TvType.Title)
                Text("Version ${versionOf(context)}", style = TvType.Meta)
            }
        }
    }
    item(key = "about") {
        Column(Modifier.padding(top = 8.dp, start = 4.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
            Text("© 2026 Last Projects", style = TvType.Meta)
            Text("GPL-3.0 license", style = TvType.Meta)
            Text("Playback by mpv (libmpv), under the GPL.", style = TvType.Meta)
        }
    }
}

private fun versionOf(context: Context): String =
    runCatching { context.packageManager.getPackageInfo(context.packageName, 0).versionName }.getOrNull() ?: "Unknown"
