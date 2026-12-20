package com.lastprojects.halo.screens.addons

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.lastprojects.halo.addons.AddonKind
import com.lastprojects.halo.addons.AddonSummary
import com.lastprojects.halo.addons.configureUrl
import com.lastprojects.halo.addons.summarizeAddon
import com.lastprojects.halo.addons.webLogoOf
import com.lastprojects.halo.api.AddonEntry
import com.lastprojects.halo.api.AddonsResponse
import com.lastprojects.halo.api.alwaysOn
import com.lastprojects.halo.api.isTurnedOff
import com.lastprojects.halo.device.DefaultAddonUrls
import com.lastprojects.halo.screens.AddonOwnership
import com.lastprojects.halo.ui.HaloAsyncImage
import com.lastprojects.halo.ui.HaloColors
import com.lastprojects.halo.ui.HaloIcons
import com.lastprojects.halo.ui.HaloRadius
import com.lastprojects.halo.ui.LocalHaloPalette

/** One installed add-on as the add-ons pages show it. */
internal data class AddonView(
    val entry: AddonEntry,
    val ownership: AddonOwnership,
    val summary: AddonSummary,
    /** One of the add-ons every list carries: it cannot be removed, configured or moved. */
    val builtIn: Boolean,
    /**
     * The viewer's own copy of an add-on the server also installs for
     * everyone, or, without an account, one another installed add-on
     * provides: that one is used instead.
     */
    val shadowed: Boolean,
    /** Its own settings page, when it has one and can be configured from here. */
    val configureUrl: String?,
    val logo: String?,
    /** One for everyone that this viewer has taken off their own Home. */
    val hiddenByViewer: Boolean = false,
    /** The viewer turned it off: Halo does not use it for them at all. */
    val turnedOff: Boolean = false,
) {
    val global: Boolean get() = ownership == AddonOwnership.Global
    val name: String get() = entry.manifest.name.ifBlank { "Unnamed add-on" }

    /** Cinemeta and OpenSubtitles: Halo needs them, so they cannot be turned off. */
    val alwaysOn: Boolean get() = entry.manifest.alwaysOn

    /** Whether it has an on/off switch: not when always on, nor a copy the server's stands in for. */
    val canTurnOff: Boolean get() = !alwaysOn && !shadowed

    /** Its catalogs are rows on Home now. */
    val showingOnHome: Boolean get() = summary.catalogCount > 0 && catalogsOn && !shadowed && !turnedOff

    /** Its Home switch is on: neither its entry nor, for one for everyone, the viewer hides its catalogs. */
    val catalogsOn: Boolean get() = !entry.hideCatalogs && !hiddenByViewer

    /**
     * The viewer can move its Home switch: always on their own; on one for
     * everyone only while the server does not hide it for everyone.
     */
    val homeSwitchMovable: Boolean get() = !global || !entry.hideCatalogs

    /** Whether "On Home" means anything for it: it has rows to show, or was hidden before it lost them. */
    val hasHomeSwitch: Boolean get() = !shadowed && (summary.catalogCount > 0 || entry.hideCatalogs)

    /**
     * Why a shadowed copy is not in use: the server's copy for everyone, or,
     * without an account, another installed add-on that provides it.
     */
    val shadowedNote: String
        get() = entry.providedBy?.takeIf { it.isNotBlank() }?.let { "Not in use: $it provides it" }
            ?: "Not in use: also installed for everyone"

    /** The line under its name on a card. */
    val subLine: String
        get() = when {
            shadowed -> shadowedNote
            turnedOff -> "Turned off"
            builtIn -> "Built in"
            summary.catalogCount > 0 -> "${summary.catalogCount} ${if (summary.catalogCount == 1) "catalog" else "catalogs"}"
            else -> summary.forLine
        }
}

/**
 * Both lists as views, the viewer's own first, each in its saved order.
 * [hiddenGlobalCatalogs] names the ones for everyone the viewer has taken off Home,
 * [disabledAddons] those they turned off.
 */
internal fun addonViews(
    addons: AddonsResponse,
    hiddenGlobalCatalogs: Set<String> = emptySet(),
    disabledAddons: Set<String> = emptySet(),
): List<AddonView> {
    fun view(entry: AddonEntry, ownership: AddonOwnership): AddonView {
        val own = ownership == AddonOwnership.User
        val builtIn = own && entry.transportUrl in DefaultAddonUrls
        val shadowed = own && entry.providedGlobally
        return AddonView(
            entry = entry,
            ownership = ownership,
            summary = summarizeAddon(entry.manifest),
            builtIn = builtIn,
            shadowed = shadowed,
            // Global add-ons are set up on the server, and a shadowed copy is
            // not the one in use.
            configureUrl = if (own && !builtIn && !shadowed) configureUrl(entry.transportUrl, entry.manifest) else null,
            logo = webLogoOf(entry.manifest),
            hiddenByViewer = !own && entry.id in hiddenGlobalCatalogs,
            turnedOff = !shadowed && isTurnedOff(entry.id, entry.manifest, disabledAddons),
        )
    }
    return addons.user.map { view(it, AddonOwnership.User) } + addons.global.map { view(it, AddonOwnership.Global) }
}

/** The add-on's logo on a dark plate in both themes, or a puzzle piece when it has none or it fails to load. */
@Composable
internal fun AddonLogo(logo: String?, size: Dp, modifier: Modifier = Modifier) {
    val shape = RoundedCornerShape(if (size > 48.dp) HaloRadius.Lg else HaloRadius.Md)
    val fallback: @Composable () -> Unit = {
        Icon(
            imageVector = HaloIcons.Addons,
            contentDescription = null,
            tint = HaloColors.OnLogoPlate,
            modifier = Modifier.size(size * 0.5f),
        )
    }
    Box(
        modifier = modifier
            .size(size)
            .clip(shape)
            .background(HaloColors.LogoPlate)
            .border(1.dp, HaloColors.Hairline, shape),
        contentAlignment = Alignment.Center,
    ) {
        if (logo == null) {
            fallback()
        } else {
            HaloAsyncImage(
                url = logo,
                contentDescription = null,
                contentScale = ContentScale.Fit,
                modifier = Modifier.size(size * 0.78f),
                failure = { Box(Modifier.align(Alignment.Center)) { fallback() } },
                backing = Color.Transparent,
            )
        }
    }
}

private val ChipShape = RoundedCornerShape(11.dp)

/** What an add-on adds, as a row of tinted chips. Each kind keeps its hue in both themes; dark inks are lighter, for contrast. */
@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun AddonKindChips(kinds: List<AddonKind>, modifier: Modifier = Modifier) {
    if (kinds.isEmpty()) return
    FlowRow(
        modifier = modifier,
        horizontalArrangement = Arrangement.spacedBy(6.dp),
        verticalArrangement = Arrangement.spacedBy(6.dp),
    ) {
        for (kind in kinds) {
            Text(
                text = kind.label(),
                color = kind.ink(),
                fontSize = 11.5.sp,
                fontWeight = FontWeight.SemiBold,
                modifier = Modifier
                    .clip(ChipShape)
                    .background(kind.tint())
                    .padding(horizontal = 9.dp, vertical = 3.dp),
            )
        }
    }
}

internal fun AddonKind.label(): String = when (this) {
    AddonKind.Catalog -> "Catalogs"
    AddonKind.Meta -> "Details"
    AddonKind.Stream -> "Streams"
    AddonKind.Subtitles -> "Subtitles"
}

@Composable
private fun AddonKind.ink(): Color {
    val dark = LocalHaloPalette.current.isDark
    return when (this) {
        AddonKind.Stream -> HaloColors.Success
        AddonKind.Catalog -> if (dark) Color(0xFF7CB8FF) else Color(0xFF00539F)
        AddonKind.Subtitles -> if (dark) Color(0xFFC7A6FF) else Color(0xFF6B2FB3)
        AddonKind.Meta -> HaloColors.TextMeta
    }
}

@Composable
private fun AddonKind.tint(): Color {
    val dark = LocalHaloPalette.current.isDark
    return when (this) {
        AddonKind.Stream -> HaloColors.Success.copy(alpha = 0.14f)
        AddonKind.Catalog -> if (dark) Color(0x247CB8FF) else Color(0x1A005FB8)
        AddonKind.Subtitles -> if (dark) Color(0x24C7A6FF) else Color(0x1F7A4BD1)
        AddonKind.Meta -> HaloColors.wash(0.07f)
    }
}
