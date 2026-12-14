package com.lastprojects.halo.screens

import androidx.compose.runtime.collectAsState
import com.lastprojects.halo.storage.SeekStepChoices
import com.lastprojects.halo.storage.ThemeChoiceStore
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import dev.chrisbanes.haze.rememberHazeState
import io.ktor.http.URLProtocol
import io.ktor.http.Url
import com.lastprojects.halo.SessionGraph
import com.lastprojects.halo.api.AddonEntry
import com.lastprojects.halo.api.UserSettings
import com.lastprojects.halo.ui.HaloColors
import com.lastprojects.halo.ui.LanguageOptions
import com.lastprojects.halo.ui.LocalHazeState
import com.lastprojects.halo.ui.SelectOption
import com.lastprojects.halo.ui.SelectSheet
import com.lastprojects.halo.ui.glassSource
import com.lastprojects.halo.ui.rememberResponsive

private const val NoLanguage = "none"
private const val RemoveAddon = "remove"

private sealed interface SettingsOverlay {
    data class Language(val kind: SettingsLanguageKind) : SettingsOverlay
    data class CatalogLanguage(val choices: List<String>) : SettingsOverlay
    data object SeekStep : SettingsOverlay
    data class Remove(val entry: AddonEntry, val ownership: AddonOwnership) : SettingsOverlay
}
/** The original app's settings surface, backed by the session graph. */
@Composable
internal fun SettingsScreen(
    graph: SessionGraph,
    themeChoice: ThemeChoiceStore,
    onSignOut: () -> Unit,
    onSignIn: () -> Unit,
    modifier: Modifier = Modifier,
    onOpenDebugGate: (() -> Unit)? = null,
) {
    val (session, uiState) = rememberSettingsSession(graph)
    val theme by themeChoice.choice.collectAsState()
    val playbackPreferences = graph.playbackPreferences
    val resumePlayback by playbackPreferences.resumePlayback.collectAsState()
    val seekStep by playbackPreferences.seekStepSeconds.collectAsState()
    var overlay by remember { mutableStateOf<SettingsOverlay?>(null) }

    // The sheets frost this screen, so the blur source is the screen's own
    // body: a sheet inside the shell's navigation-host source samples nothing
    // and comes out clear. See `LocalHazeState`.
    val bodyHaze = rememberHazeState()
    val responsive = rememberResponsive()

    CompositionLocalProvider(LocalHazeState provides bodyHaze) {
        Box(modifier.fillMaxSize().background(HaloColors.Background)) {
            Box(Modifier.fillMaxSize().glassSource(bodyHaze), contentAlignment = Alignment.TopCenter) {
                SettingsContent(
                    state = uiState,
                    userAddonUrl = session.userAddonUrl,
                    globalAddonUrl = session.globalAddonUrl,
                    onUserAddonUrlChange = { session.userAddonUrl = it },
                    onGlobalAddonUrlChange = { session.globalAddonUrl = it },
                    onAddAddon = session::addAddon,
                    onToggleCatalogs = session::toggleCatalogs,
                    onRemoveAddon = { entry, ownership -> overlay = SettingsOverlay.Remove(entry, ownership) },
                    onOpenLanguage = { overlay = SettingsOverlay.Language(it) },
                    onOpenCatalogLanguage = { overlay = SettingsOverlay.CatalogLanguage(it) },
                    onAutoplayChange = session::updateAutoplay,
                    onPreferredOnlyChange = session::updateSubtitlePreferredOnly,
                    devicePlayback = DevicePlaybackSettings(
                        resume = resumePlayback,
                        seekStepSeconds = seekStep,
                        onResumeChange = playbackPreferences::setResumePlayback,
                        onOpenSeekStep = { overlay = SettingsOverlay.SeekStep },
                    ),
                    theme = theme,
                    onThemeChange = themeChoice::set,
                    onSignOut = onSignOut,
                    onSignIn = onSignIn,
                    accountAvatar = { size -> AccountAvatar(graph, onClick = null, size = size) },
                    tmdbKeyCard = if (graph.signedIn) null else { { TmdbKeyCard(graph) } },
                    onOpenDebugGate = onOpenDebugGate,
                )
            }

            when (val activeOverlay = overlay) {
                is SettingsOverlay.Language -> {
                    val settings = uiState.settings ?: UserSettings.Empty
                    val selected = activeOverlay.kind.selectedIn(settings)
                    SelectSheet(
                        visible = true,
                        title = activeOverlay.kind.title,
                        description = activeOverlay.kind.description,
                        options = listOf(
                            SelectOption(
                                key = NoLanguage,
                                label = activeOverlay.kind.noneLabel,
                                selected = selected == null,
                            ),
                        ) + LanguageOptions.map { language ->
                            SelectOption(
                                key = language.code,
                                label = language.label,
                                selected = selected == language.code,
                            )
                        },
                        onSelect = { key -> session.updateLanguage(activeOverlay.kind, key.takeUnless { it == NoLanguage }) },
                        onClose = { overlay = null },
                    bottomClearance = responsive.floatingBarClearance,
                    )
                }
                is SettingsOverlay.CatalogLanguage -> {
                    val selected = uiState.settings?.catalogLanguage?.takeIf { it in activeOverlay.choices }
                    SelectSheet(
                        visible = true,
                        title = "Language rows on Home",
                        description = "Rows such as TMDB's Language row show titles in this language.",
                        options = listOf(
                            SelectOption(key = NoLanguage, label = "Addon default", selected = selected == null),
                        ) + activeOverlay.choices.map { language ->
                            SelectOption(key = language, label = language, selected = selected == language)
                        },
                        onSelect = { key -> session.updateCatalogLanguage(key.takeUnless { it == NoLanguage }) },
                        onClose = { overlay = null },
                        bottomClearance = responsive.floatingBarClearance,
                    )
                }
                SettingsOverlay.SeekStep -> SelectSheet(
                    visible = true,
                    title = "Skip length",
                    description = "How far the skip buttons and a double tap jump.",
                    options = SeekStepChoices.map { seconds ->
                        SelectOption(key = seconds.toString(), label = "$seconds seconds", selected = seconds == seekStep)
                    },
                    onSelect = { key -> key.toIntOrNull()?.let(playbackPreferences::setSeekStepSeconds) },
                    onClose = { overlay = null },
                    bottomClearance = responsive.floatingBarClearance,
                )
                is SettingsOverlay.Remove -> SelectSheet(
                    visible = true,
                    title = "Remove addon?",
                    description = activeOverlay.entry.manifest.name,
                    options = listOf(
                        SelectOption(
                            key = RemoveAddon,
                            label = "Remove addon",
                            detail = "This removes it from ${if (activeOverlay.ownership == AddonOwnership.Global) "every user" else "your account"}.",
                            destructive = true,
                        ),
                    ),
                    onSelect = { session.removeAddon(activeOverlay.entry, activeOverlay.ownership) },
                    onClose = { overlay = null },
                    bottomClearance = responsive.floatingBarClearance,
                )
                null -> Unit
            }
        }
    }
}

internal fun normalizedAddonUrl(raw: String): String? {
    val trimmed = raw.trim()
    if (trimmed.isEmpty()) return null
    val schemeSeparator = trimmed.indexOf("://")
    if (schemeSeparator <= 0) return null
    val scheme = trimmed.substring(0, schemeSeparator).lowercase()
    if (scheme != "http" && scheme != "https") return null
    val parsed = try {
        Url(trimmed)
    } catch (_: IllegalArgumentException) {
        return null
    }
    if (parsed.protocol != URLProtocol.HTTP && parsed.protocol != URLProtocol.HTTPS) return null
    if (parsed.host.isBlank()) return null
    return parsed.toString()
}
