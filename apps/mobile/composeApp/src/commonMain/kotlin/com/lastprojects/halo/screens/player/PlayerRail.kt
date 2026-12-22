package com.lastprojects.halo.screens.player

import com.lastprojects.halo.ui.HaloPalette
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.WindowInsetsSides
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.only
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawing
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.foundation.ScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.compositeOver
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.lastprojects.halo.api.SubtitleOutline
import com.lastprojects.halo.player.PlayerChapter
import com.lastprojects.halo.player.PlayerTracks
import com.lastprojects.halo.ui.HaloColors
import com.lastprojects.halo.ui.PlayerIcons
import com.lastprojects.halo.ui.HaloPlayerColors
import com.lastprojects.halo.ui.HaloRadius
import com.lastprojects.halo.ui.Segmented

private val RailScrim = Color(red = 4f / 255f, green = 5f / 255f, blue = 8f / 255f, alpha = 0.5f)

/**
 * The design's rail fill is translucent because it is meant to sit over a 30dp
 * backdrop blur, and there is no blur to be had over video: the picture is
 * painted by the platform below the whole composition, so nothing in the Compose
 * tree can sample it. Flattened onto the app background instead, which is the
 * same fallback `HaloGlass` takes when no blur source is registered, and for the
 * same reason: translucency with sharp content behind it does not read as glass,
 * it reads as a panel that failed to draw.
 */
private val RailPanelFill = HaloPlayerColors.RailFill.compositeOver(HaloPalette.Dark.background)
private val RailEdge = Color.White.copy(alpha = 0.11f)
private val CloseButtonFill = Color.White.copy(alpha = 0.08f)
private val RailCornerRadius = 22.dp

private const val AudioLabel = "Audio"
private const val SubtitlesLabel = "Subtitles"
private const val SpeedLabel = "Speed"
private const val TracksLabel = "Tracks"
private const val AppearanceLabel = "Appearance"
private const val ChaptersLabel = "Chapters"

/**
 * The one panel for audio, subtitles and speed, and for the chapters, which
 * have it to themselves: a place to go to, not a playback setting.
 *
 * It replaces both of the old player's surfaces: a half-width side sheet for
 * track selection and a separate full-screen overlay for subtitle appearance.
 * Being narrow and side-anchored is the functional part, not a style choice.
 * Subtitle size and delay can only sensibly be judged against the picture they
 * apply to, and a full-screen panel hides exactly that.
 *
 * Everything here applies to the running core. Nothing reloads, which is what
 * the header says out loud, because the old player could not do it and the
 * habit of expecting a reload is worth breaking explicitly.
 */
@Composable
internal fun PlayerRail(
    tab: RailTab,
    subtitlePane: SubtitlePane,
    metrics: PlayerMetrics,
    tracks: PlayerTracks,
    subtitleScale: Double,
    subtitleDelaySeconds: Double,
    subtitleFont: String?,
    subtitleOutline: SubtitleOutline,
    subtitleShadow: Boolean,
    trackStyling: Boolean,
    selectedAddonSubtitleId: String?,
    bundledSubtitleFonts: Set<String>,
    addonSubtitles: List<AddonSubtitleOption>,
    addonSubtitlesFetching: Boolean,
    subtitleLoadError: String?,
    /** The standing preference, which decides the order the languages fold in. */
    preferredSubtitleLang: String?,
    expandedSubtitleLanguages: Set<String>?,
    audioDelaySeconds: Double,
    playbackRate: Double,
    onSelectTab: (RailTab) -> Unit,
    onSelectSubtitlePane: (SubtitlePane) -> Unit,
    onClose: () -> Unit,
    onSelectSubtitleTrack: (String?) -> Unit,
    onSelectAddonSubtitle: (AddonSubtitleOption) -> Unit,
    /** Carries the set it saw, so a toggle cannot act on a stale expansion. */
    onToggleSubtitleLanguage: (String, Set<String>) -> Unit,
    onSubtitleScaleChange: (Double) -> Unit,
    onSubtitleDelayChange: (Double) -> Unit,
    onSubtitleOutlineChange: (SubtitleOutline) -> Unit,
    onSubtitleShadowChange: (Boolean) -> Unit,
    onTrackStylingChange: (Boolean) -> Unit,
    onSubtitleFontChange: (String?) -> Unit,
    onSelectAudioTrack: (String?) -> Unit,
    onAudioDelayChange: (Double) -> Unit,
    onPlaybackRateChange: (Double) -> Unit,
    modifier: Modifier = Modifier,
    /** Colour, box and raise; the preview harness leaves them at their defaults. */
    subtitleLook: SubtitleLook = SubtitleLook(),
    onSubtitleLookChange: (SubtitleLook) -> Unit = {},
    secondarySubtitleLang: String? = null,
    subtitlePreferredOnly: Boolean = false,
    showAllSubtitleLanguages: Boolean = false,
    onShowAllSubtitleLanguages: () -> Unit = {},
    chapters: List<PlayerChapter> = emptyList(),
    /** The place in [chapters] of the one playing; -1 before the first. */
    currentChapter: Int = -1,
    onSelectChapter: (PlayerChapter) -> Unit = {},
) {
    Box(modifier.fillMaxSize()) {
        // Tapping away closes, which is the fastest way out of a panel that
        // covers the picture it is tuning. No ripple: this is a dismiss target,
        // not a button.
        Box(
            Modifier
                .fillMaxSize()
                .background(RailScrim)
                .clickable(
                    interactionSource = remember { MutableInteractionSource() },
                    indication = null,
                    onClickLabel = "Close playback options",
                    onClick = onClose,
                ),
        )

        val shape = RoundedCornerShape(topStart = RailCornerRadius, bottomStart = RailCornerRadius)
        Box(
            modifier = Modifier
                .align(Alignment.CenterEnd)
                .width(metrics.railWidth)
                .fillMaxHeight(),
        ) {
        Column(
            modifier = Modifier
                .fillMaxSize()
                .clip(shape)
                .background(RailPanelFill)
                // Swallows taps so they do not reach the dismiss scrim behind.
                .clickable(
                    interactionSource = remember { MutableInteractionSource() },
                    indication = null,
                    onClick = {},
                )
                // The panel is full-bleed but its contents are not: the fill
                // runs to the edges while the header clears the status bar.
                //
                // Every side except the starting one, which this panel cannot
                // touch: it is pinned to the end edge at a fixed width, so the
                // landscape cutout inset — 51dp of it on a hole-punch phone —
                // belongs to screen the rail never covers. windowInsetsPadding
                // applies the window's insets wherever the element sits rather
                // than only where it overlaps them, so taking that side pushed
                // every control off centre inside the panel.
                .windowInsetsPadding(
                    WindowInsets.safeDrawing.only(WindowInsetsSides.End + WindowInsetsSides.Vertical),
                ),
        ) {
            if (tab == RailTab.Chapters) {
                RailHeader(title = ChaptersLabel, detail = null, onClose = onClose)
                ChapterList(
                    chapters = chapters,
                    current = currentChapter,
                    onSelect = onSelectChapter,
                    modifier = Modifier.weight(1f),
                )
                return@Column
            }

            RailHeader(title = "Playback", detail = "Applies live, nothing reloads", onClose = onClose)

            Segmented(
                options = listOf(AudioLabel, SubtitlesLabel, SpeedLabel),
                value = tab.label(),
                onChange = { label -> onSelectTab(label.toRailTab()) },
                modifier = Modifier.padding(start = 18.dp, end = 18.dp, bottom = 14.dp),
            )

            // Pinned above the scroll, which is the whole point: appearance is
            // reached by a tap rather than by scrolling past however many
            // results the addons returned.
            if (tab == RailTab.Subtitles) {
                Segmented(
                    options = listOf(TracksLabel, AppearanceLabel),
                    value = subtitlePane.label(),
                    onChange = { label -> onSelectSubtitlePane(label.toSubtitlePane()) },
                    modifier = Modifier.padding(start = 18.dp, end = 18.dp, bottom = 14.dp),
                )
            }

            // One scroll position per pane, not one for the panel. Shared, a
            // switch lands wherever the previous list had been scrolled to,
            // which put Appearance's first control above the visible area — the
            // scroll this split exists to remove, arriving by another route.
            val scroll = remember(tab, subtitlePane) { ScrollState(0) }
            Column(
                modifier = Modifier
                    .weight(1f)
                    .verticalScroll(scroll)
                    .padding(start = 18.dp, end = 18.dp, bottom = 20.dp),
                verticalArrangement = Arrangement.spacedBy(10.dp),
            ) {
                when (tab) {
                    RailTab.Subtitles -> when (subtitlePane) {
                        SubtitlePane.Tracks -> SubtitleTracksTab(
                            tracks = tracks,
                            selectedAddonId = selectedAddonSubtitleId,
                            addonSubtitles = addonSubtitles,
                            addonSubtitlesFetching = addonSubtitlesFetching,
                            subtitleLoadError = subtitleLoadError,
                            preferredLang = preferredSubtitleLang,
                            expandedLanguages = expandedSubtitleLanguages,
                            onSelectTrack = onSelectSubtitleTrack,
                            onSelectAddonSubtitle = onSelectAddonSubtitle,
                            onToggleLanguage = onToggleSubtitleLanguage,
                            secondaryLang = secondarySubtitleLang,
                            preferredOnly = subtitlePreferredOnly,
                            showAllLanguages = showAllSubtitleLanguages,
                            onShowAllLanguages = onShowAllSubtitleLanguages,
                        )
                        SubtitlePane.Appearance -> SubtitleAppearanceTab(
                            tracks = tracks,
                            subtitleScale = subtitleScale,
                            subtitleDelaySeconds = subtitleDelaySeconds,
                            subtitleFont = subtitleFont,
                            subtitleOutline = subtitleOutline,
                            subtitleShadow = subtitleShadow,
                            trackStyling = trackStyling,
                            bundledFonts = bundledSubtitleFonts,
                            captionBaseSize = metrics.captionSize,
                            onScaleChange = onSubtitleScaleChange,
                            onDelayChange = onSubtitleDelayChange,
                            onOutlineChange = onSubtitleOutlineChange,
                            onShadowChange = onSubtitleShadowChange,
                            onTrackStylingChange = onTrackStylingChange,
                            onFontChange = onSubtitleFontChange,
                            look = subtitleLook,
                            onLookChange = onSubtitleLookChange,
                        )
                    }
                    RailTab.Audio -> AudioTab(
                        tracks = tracks,
                        audioDelaySeconds = audioDelaySeconds,
                        onSelectTrack = onSelectAudioTrack,
                        onDelayChange = onAudioDelayChange,
                    )
                    RailTab.Speed -> SpeedTab(
                        rate = playbackRate,
                        onRateChange = onPlaybackRateChange,
                    )
                    // Drawn above, without the tabs.
                    RailTab.Chapters -> Unit
                }
            }
        }

            // The visible edge, drawn over the panel rather than as part of it
            // so the rounded corners carry it too. Non-interactive.
            Box(Modifier.fillMaxSize().border(1.dp, RailEdge, shape))
        }
    }
}

@Composable
private fun RailHeader(title: String, detail: String?, onClose: () -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .padding(start = 18.dp, end = 18.dp, top = 16.dp, bottom = 12.dp),
        horizontalArrangement = Arrangement.spacedBy(10.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Column(modifier = Modifier.weight(1f)) {
            Text(text = title, color = HaloColors.Text, fontSize = 17.sp, fontWeight = FontWeight.Bold)
            if (detail != null) Text(text = detail, color = HaloColors.TextDim, fontSize = 11.5.sp)
        }
        Box(
            modifier = Modifier
                .size(34.dp)
                .clip(RoundedCornerShape(HaloRadius.Pill))
                .background(CloseButtonFill)
                .clickable(role = Role.Button, onClick = onClose),
            contentAlignment = Alignment.Center,
        ) {
            Icon(
                imageVector = PlayerIcons.Close,
                contentDescription = "Close playback options",
                tint = HaloColors.Text,
                modifier = Modifier.size(18.dp),
            )
        }
    }
}

private fun RailTab.label(): String = when (this) {
    RailTab.Audio -> AudioLabel
    RailTab.Subtitles -> SubtitlesLabel
    RailTab.Speed -> SpeedLabel
    RailTab.Chapters -> ChaptersLabel
}

private fun String.toRailTab(): RailTab = when (this) {
    AudioLabel -> RailTab.Audio
    SpeedLabel -> RailTab.Speed
    else -> RailTab.Subtitles
}

private fun SubtitlePane.label(): String = when (this) {
    SubtitlePane.Tracks -> TracksLabel
    SubtitlePane.Appearance -> AppearanceLabel
}

private fun String.toSubtitlePane(): SubtitlePane = when (this) {
    AppearanceLabel -> SubtitlePane.Appearance
    else -> SubtitlePane.Tracks
}
