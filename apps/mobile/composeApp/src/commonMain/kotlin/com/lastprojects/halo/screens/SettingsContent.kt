package com.lastprojects.halo.screens

import com.lastprojects.halo.storage.ThemeChoice
import com.lastprojects.halo.ui.monoStyle
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.lastprojects.halo.api.AddonEntry
import com.lastprojects.halo.api.AddonsResponse
import com.lastprojects.halo.api.Me
import com.lastprojects.halo.api.UserSettings
import com.lastprojects.halo.browse.homeLanguageChoices
import com.lastprojects.halo.device.DefaultAddonUrls
import com.lastprojects.halo.ui.HaloColors
import com.lastprojects.halo.ui.HaloSpacing
import com.lastprojects.halo.ui.HaloType
import com.lastprojects.halo.ui.languageLabel
import com.lastprojects.halo.ui.rememberResponsive

internal enum class SettingsLanguageKind(
    /** The picker's title. */
    val title: String,
    /** The first row, which clears the choice. */
    val noneLabel: String,
    /** A line under the title, when the choice needs one. */
    val description: String? = null,
) {
    Audio("Default audio language", "Auto (first track)"),
    Subtitles("Default subtitles", "Off"),
    SecondAudio("Second audio language", "None", "Used when no track speaks the first."),
    SecondSubtitles("Second subtitle language", "None", "Used when none is found in the first."),
    ;

    /** The stored choice this picker edits. */
    fun selectedIn(settings: UserSettings): String? = when (this) {
        Audio -> settings.preferredAudioLang
        Subtitles -> settings.preferredSubtitleLang
        SecondAudio -> settings.secondaryAudioLang
        SecondSubtitles -> settings.secondarySubtitleLang
    }
}

/**
 * The playback choices kept on this device rather than in the account: whether
 * a video opens where it was left, and how far a skip jumps.
 */
internal class DevicePlaybackSettings(
    val resume: Boolean = true,
    val seekStepSeconds: Int = 10,
    val onResumeChange: (Boolean) -> Unit = {},
    val onOpenSeekStep: () -> Unit = {},
)

internal enum class AddonOwnership {
    User,
    Global,
}

internal data class SettingsUiState(
    /** False for Halo without an account: no server, nothing to sign out of. */
    val signedIn: Boolean = true,
    /** Addons the account refused when the phone's data moved into it on sign-in. */
    val addonsNotMoved: List<String> = emptyList(),
    /** The last measured round trip to the server; null until one has completed. */
    val latencyMillis: Long? = null,
    val addons: AddonsResponse? = null,
    val account: Me? = null,
    val settings: UserSettings? = null,
    val accountFetching: Boolean = false,
    val settingsFetching: Boolean = false,
    val addonsError: Boolean = false,
    val accountError: Boolean = false,
    val settingsError: Boolean = false,
    val pendingAction: String? = null,
    val mutationError: String? = null,
)

@Composable
internal fun SettingsContent(
    state: SettingsUiState,
    userAddonUrl: String,
    globalAddonUrl: String,
    onUserAddonUrlChange: (String) -> Unit,
    onGlobalAddonUrlChange: (String) -> Unit,
    onAddAddon: (AddonOwnership) -> Unit,
    onToggleCatalogs: (AddonEntry, AddonOwnership) -> Unit,
    onRemoveAddon: (AddonEntry, AddonOwnership) -> Unit,
    onOpenLanguage: (SettingsLanguageKind) -> Unit,
    /** Opens the language picker for Home's language rows, with the languages they offer. */
    onOpenCatalogLanguage: (List<String>) -> Unit,
    onAutoplayChange: (Boolean) -> Unit,
    /** This device's theme choice, which never syncs. */
    theme: ThemeChoice,
    onPreferredOnlyChange: (Boolean) -> Unit = {},
    devicePlayback: DevicePlaybackSettings = DevicePlaybackSettings(),
    onThemeChange: (ThemeChoice) -> Unit,
    onSignOut: () -> Unit,
    onSignIn: () -> Unit,
    onOpenDebugGate: (() -> Unit)?,
    /** The account's picture at a given size; the screen supplies it, as it needs the session. */
    accountAvatar: @Composable (Dp) -> Unit = {},
    /** Halo without an account's TMDB key card, under the account card; null when signed in. */
    tmdbKeyCard: (@Composable () -> Unit)? = null,
    modifier: Modifier = Modifier,
) {
    val responsive = rememberResponsive()
    // A tablet held sideways gets the desktop's page: the form beside a rail
    // of its sections, which carries the title and the credits instead.
    val wide = usesWideSettings(responsive)
    val blocks = settingsBlocks(
        state = state,
        userAddonUrl = userAddonUrl,
        globalAddonUrl = globalAddonUrl,
        onUserAddonUrlChange = onUserAddonUrlChange,
        onGlobalAddonUrlChange = onGlobalAddonUrlChange,
        onAddAddon = onAddAddon,
        onToggleCatalogs = onToggleCatalogs,
        onRemoveAddon = onRemoveAddon,
        onOpenLanguage = onOpenLanguage,
        onOpenCatalogLanguage = onOpenCatalogLanguage,
        onAutoplayChange = onAutoplayChange,
        onPreferredOnlyChange = onPreferredOnlyChange,
        devicePlayback = devicePlayback,
        theme = theme,
        onThemeChange = onThemeChange,
        onSignOut = onSignOut,
        onSignIn = onSignIn,
        onOpenDebugGate = onOpenDebugGate,
        accountAvatar = accountAvatar,
        tmdbKeyCard = tmdbKeyCard,
        withTitleAndCredits = !wide,
    )
    if (wide) {
        WideSettings(blocks, signedIn = state.signedIn, modifier = modifier)
        return
    }

    LazyColumn(
        modifier = modifier
            .fillMaxHeight()
            // Inside the content area rather than the window: the navigation
            // rail moves the optical centre, and a form centred on the window
            // reads as pushed to one side.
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
        items(items = blocks, key = { it.key }) { it.content() }
    }
}

/** The sections of the form, in its order; the wide layout's rail lists them. */
internal enum class SettingsSection {
    Addons,
    Home,
    Appearance,
    Playback,
    Account,
    Developer,
}

/** One entry of the form: its list key, the section it begins if it begins one, and what it draws. */
internal class SettingsBlock(
    val key: String,
    val starts: SettingsSection? = null,
    val content: @Composable () -> Unit,
)

/**
 * The form, as an ordered list both layouts draw: the phone as one column, a
 * landscape tablet beside a rail that needs to know where each section begins.
 */
private fun settingsBlocks(
    state: SettingsUiState,
    userAddonUrl: String,
    globalAddonUrl: String,
    onUserAddonUrlChange: (String) -> Unit,
    onGlobalAddonUrlChange: (String) -> Unit,
    onAddAddon: (AddonOwnership) -> Unit,
    onToggleCatalogs: (AddonEntry, AddonOwnership) -> Unit,
    onRemoveAddon: (AddonEntry, AddonOwnership) -> Unit,
    onOpenLanguage: (SettingsLanguageKind) -> Unit,
    onOpenCatalogLanguage: (List<String>) -> Unit,
    onAutoplayChange: (Boolean) -> Unit,
    onPreferredOnlyChange: (Boolean) -> Unit,
    devicePlayback: DevicePlaybackSettings,
    theme: ThemeChoice,
    onThemeChange: (ThemeChoice) -> Unit,
    onSignOut: () -> Unit,
    onSignIn: () -> Unit,
    onOpenDebugGate: (() -> Unit)?,
    accountAvatar: @Composable (Dp) -> Unit,
    tmdbKeyCard: (@Composable () -> Unit)?,
    withTitleAndCredits: Boolean,
): List<SettingsBlock> = buildList {
    val preferences = state.settings ?: UserSettings.Empty
    val canMutate = state.pendingAction == null
    fun item(key: String, starts: SettingsSection? = null, content: @Composable () -> Unit) {
        add(SettingsBlock(key, starts, content))
    }

    if (withTitleAndCredits) item(key = "header") { ScreenHeader(title = "Settings") }

    state.mutationError?.let { message ->
        item(key = "mutation-error") { ErrorBanner(message) }
    }
    if (state.addonsNotMoved.isNotEmpty()) {
        item(key = "addons-not-moved") { ErrorBanner(addonsNotMovedMessage(state.addonsNotMoved)) }
    }

    item(key = "addons-label", starts = SettingsSection.Addons) { SettingsGroupLabel("Addons") }
    item(key = "addons-card") {
        when {
            state.addons == null && state.addonsError -> SettingsStateCard("Could not load your addons.")
            state.addons == null -> SettingsLoadingCard("Loading addons")
            else -> SettingsCard {
                AddonUrlRow(
                    value = userAddonUrl,
                    label = "Personal addon URL",
                    enabled = canMutate,
                    busy = state.pendingAction == "user-add",
                    onValueChange = onUserAddonUrlChange,
                    onSubmit = { onAddAddon(AddonOwnership.User) },
                )
                if (state.addons.user.isNotEmpty()) SettingsDivider()
                if (state.addons.user.isEmpty()) {
                    EmptySettingsRow("No personal addons yet.")
                } else {
                    state.addons.user.forEachIndexed { index, addon ->
                        AddonRow(
                            addon = addon,
                            ownership = AddonOwnership.User,
                            enabled = canMutate,
                            busy = state.pendingAction?.endsWith(addon.id) == true,
                            onToggleCatalogs = onToggleCatalogs,
                            onRemove = onRemoveAddon,
                            // The built-in addons are what Halo needs to browse
                            // at all, so they have no delete button, signed in
                            // or not, as on the desktop app.
                            removable = addon.transportUrl !in DefaultAddonUrls,
                        )
                        if (index != state.addons.user.lastIndex) SettingsDivider()
                    }
                }
            }
        }
    }

    val globalAddons = state.addons?.global.orEmpty()
    if (state.account?.isAdmin == true || globalAddons.isNotEmpty()) {
        item(key = "global-label") {
            SettingsGroupLabel(if (state.account?.isAdmin == true) "Global, admin" else "Global")
        }
        item(key = "global-card") {
            SettingsCard {
                if (state.account?.isAdmin == true) {
                    AddonUrlRow(
                        value = globalAddonUrl,
                        label = "Global addon URL",
                        enabled = canMutate,
                        busy = state.pendingAction == "global-add",
                        onValueChange = onGlobalAddonUrlChange,
                        onSubmit = { onAddAddon(AddonOwnership.Global) },
                    )
                    SettingsDivider()
                }
                if (globalAddons.isEmpty()) {
                    EmptySettingsRow("No global addons yet.")
                } else {
                    globalAddons.forEachIndexed { index, addon ->
                        AddonRow(
                            addon = addon,
                            ownership = AddonOwnership.Global,
                            enabled = canMutate && state.account?.isAdmin == true,
                            busy = state.pendingAction?.endsWith(addon.id) == true,
                            onToggleCatalogs = onToggleCatalogs,
                            onRemove = onRemoveAddon,
                            // Global addons are managed on the server, never
                            // removed from an app, admin or not.
                            removable = false,
                        )
                        if (index != globalAddons.lastIndex) SettingsDivider()
                    }
                }
            }
        }
    }

    // Only when an installed addon has a language row (TMDB's "Language"
    // row); with none, there is nothing for the setting to change.
    val languageChoices = state.addons?.let { homeLanguageChoices(it.user + it.global) }
    if (languageChoices != null) {
        item(key = "home-label", starts = SettingsSection.Home) { SettingsGroupLabel("Home") }
        item(key = "home-card") {
            SettingsCard {
                SettingValueRow(
                    label = "Language rows",
                    value = preferences.catalogLanguage?.takeIf { it in languageChoices } ?: "Addon default",
                    enabled = state.settings != null && canMutate,
                    onClick = { onOpenCatalogLanguage(languageChoices) },
                )
            }
            Text(
                text = "Rows such as TMDB's Language row show titles in this language.",
                style = HaloType.Caption,
                modifier = Modifier.padding(top = HaloSpacing.Sm, start = HaloSpacing.Xs),
            )
        }
    }

    if (state.account == null && (state.accountFetching || state.accountError)) {
        item(key = "account-state") {
            val text = if (state.accountError) {
                "Admin controls are unavailable because account details could not be loaded."
            } else {
                "Checking account permissions..."
            }
            Text(
                text = text,
                style = HaloType.Caption,
                modifier = Modifier.padding(top = HaloSpacing.Sm, start = HaloSpacing.Xs),
            )
        }
    }

    item(key = "appearance-label", starts = SettingsSection.Appearance) { SettingsGroupLabel("Appearance") }
    item(key = "appearance-card") {
        SettingsCard { ThemeSettingRow(choice = theme, onChoose = onThemeChange) }
    }

    item(key = "playback-label", starts = SettingsSection.Playback) { SettingsGroupLabel("Playback") }
    item(key = "playback-card") {
        SettingsCard {
            val ready = state.settings != null && canMutate
            // A second language only stands in for the first, so it waits for one.
            val hasAudio = !preferences.preferredAudioLang.isNullOrBlank()
            val hasSubtitles = !preferences.preferredSubtitleLang.isNullOrBlank()
            SettingValueRow(
                label = "Default audio language",
                value = preferences.preferredAudioLang?.let(::languageLabel) ?: "Auto",
                enabled = ready,
                onClick = { onOpenLanguage(SettingsLanguageKind.Audio) },
            )
            SettingsDivider()
            SettingValueRow(
                label = "Second audio language",
                value = preferences.secondaryAudioLang?.takeIf { hasAudio }?.let(::languageLabel) ?: "None",
                enabled = ready && hasAudio,
                onClick = { onOpenLanguage(SettingsLanguageKind.SecondAudio) },
            )
            SettingsDivider()
            SettingValueRow(
                label = "Default subtitles",
                value = preferences.preferredSubtitleLang?.let(::languageLabel) ?: "Off",
                enabled = ready,
                onClick = { onOpenLanguage(SettingsLanguageKind.Subtitles) },
            )
            SettingsDivider()
            SettingValueRow(
                label = "Second subtitle language",
                value = preferences.secondarySubtitleLang?.takeIf { hasSubtitles }?.let(::languageLabel) ?: "None",
                enabled = ready && hasSubtitles,
                onClick = { onOpenLanguage(SettingsLanguageKind.SecondSubtitles) },
            )
            SettingsDivider()
            SettingSwitchRow(
                label = "Only these subtitle languages",
                detail = "Hides subtitles in other languages, the file's own too",
                checked = hasSubtitles && preferences.subtitlePreferredOnly == true,
                interactive = ready && hasSubtitles,
                busy = state.pendingAction == "preferred-only",
                onChange = onPreferredOnlyChange,
            )
            SettingsDivider()
            AutoplayRow(
                enabled = preferences.autoplayNextEpisode ?: true,
                interactive = ready,
                busy = state.pendingAction == "autoplay",
                onChange = onAutoplayChange,
            )
            SettingsDivider()
            SettingSwitchRow(
                label = "Resume where you stopped",
                detail = "Opens a video at its saved position",
                checked = devicePlayback.resume,
                interactive = true,
                busy = false,
                onChange = devicePlayback.onResumeChange,
            )
            SettingsDivider()
            SettingValueRow(
                label = "Skip length",
                value = "${devicePlayback.seekStepSeconds} seconds",
                enabled = true,
                onClick = devicePlayback.onOpenSeekStep,
            )
        }
    }
    if (state.settings == null && (state.settingsFetching || state.settingsError)) {
        item(key = "settings-state") {
            Text(
                text = if (state.settingsError) {
                    "Playback preferences could not be loaded."
                } else {
                    "Loading playback preferences..."
                },
                style = HaloType.Caption,
                modifier = Modifier.padding(top = HaloSpacing.Sm, start = HaloSpacing.Xs),
            )
        }
    }

    if (!state.signedIn) {
        item(key = "account-label", starts = SettingsSection.Account) { SettingsGroupLabel("Account") }
        item(key = "account-card") {
            SettingsCard {
                ProfileRow(name = "This phone", caption = "NOT SIGNED IN", avatar = { accountAvatar(ProfileAvatarSize) })
                SettingsDivider()
                Text(
                    text = "Your library, history and addons are kept on this phone. Sign in to sync them.",
                    style = HaloType.Body.copy(color = HaloColors.TextDim),
                    modifier = Modifier.padding(horizontal = HaloSpacing.Md, vertical = 13.dp),
                )
                SettingsDivider()
                ActionSettingRow(label = "Sign in", onClick = onSignIn)
            }
        }
        tmdbKeyCard?.let { card ->
            item(key = "tmdb-key") { Box(Modifier.padding(top = HaloSpacing.Md)) { card() } }
        }
    }

    if (state.signedIn) item(key = "server-label", starts = SettingsSection.Account) { SettingsGroupLabel("Server & account") }
    if (state.signedIn) item(key = "server-card") {
        val connected = state.account != null || state.addons != null || state.settings != null
        val account = state.account
        SettingsCard {
            ProfileRow(
                name = account?.let { accountDisplayName(it.username) } ?: "…",
                caption = accountLabel(account),
                avatar = { accountAvatar(ProfileAvatarSize) },
            )
            SettingsDivider()
            StaticSettingRow(label = "Signed in as", value = account?.username ?: "…")
            SettingsDivider()
            StaticSettingRow(label = "Latency", value = state.latencyMillis?.let { "$it ms" } ?: "...")
            SettingsDivider()
            StatusRow(connected = connected)
        }
    }

    if (state.signedIn) item(key = "sign-out") {
        Box(
            modifier = Modifier
                .padding(top = HaloSpacing.Lg)
                .fillMaxWidth()
                .clip(SettingsCardShape)
                .background(HaloColors.Glass)
                .border(1.dp, HaloColors.GlassBorder, SettingsCardShape)
                .clickable(role = Role.Button, onClick = onSignOut)
                .padding(vertical = HaloSpacing.Md),
            contentAlignment = Alignment.Center,
        ) {
            Text("Sign Out", color = HaloColors.Danger, fontSize = 15.sp, fontWeight = FontWeight.SemiBold)
        }
    }

    if (onOpenDebugGate != null) {
        item(key = "developer-label", starts = SettingsSection.Developer) { SettingsGroupLabel("Developer") }
        item(key = "developer-card") {
            SettingsCard {
                ActionSettingRow(label = "Debug gate", onClick = onOpenDebugGate)
            }
        }
    }

    // Who made it and under what terms, as the desktop's About panel says.
    // The wide layout's rail says it instead.
    if (withTitleAndCredits) item(key = "credits") {
        Column(
            modifier = Modifier.fillMaxWidth().padding(top = HaloSpacing.Lg),
            horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.spacedBy(3.dp),
        ) {
            Text("© 2026 Last Projects", style = monoStyle(11.5.sp, color = HaloColors.TextDim))
            Text("GPL-3.0 license", style = monoStyle(11.5.sp, color = HaloColors.TextDim))
        }
    }
}

internal fun addonsNotMovedMessage(names: List<String>): String {
    val one = names.size == 1
    return "${names.joinToString(", ")} could not be added to your account because " +
        "${if (one) "it" else "they"} did not load. Halo kept ${if (one) "it" else "them"} on this phone and " +
        "tries again each time it starts. Signing out shows ${if (one) "it" else "them"} again."
}

private val ProfileAvatarSize = 48.dp
