package com.lastprojects.halo.addons

import com.lastprojects.halo.api.Manifest
import com.lastprojects.halo.api.ManifestCatalog
import io.ktor.http.Url

/*
 * What the add-ons page says about an add-on, and the rules for changing one,
 * ported from the desktop's `core/addons/AddonSummary`, `AddonProtocol` and
 * `AddonList`, with their tests.
 */

/** A kind of thing an add-on adds, in the order the page lists them. */
internal enum class AddonKind { Catalog, Meta, Stream, Subtitles }

/**
 * What an add-on adds, read from the facts its manifest must declare (its
 * resources, types and catalogs), never from its free-text description,
 * which add-ons fill with anything from a provider list to a settings dump.
 */
internal data class AddonSummary(
    /** What it adds, in [AddonKind] order. Resources Halo does not use are left out. */
    val kinds: List<AddonKind>,
    /** What it is for, from its types: "Movies and series". Empty when it names none. */
    val forLine: String,
    /** The catalogs that can be browsed as rows, each name once. */
    val catalogNames: List<String>,
    /** How many such catalogs there are; a name shared by a movie and a series catalog counts twice, as Home shows two rows. */
    val catalogCount: Int,
)

/** A catalog Home can show as a row: nothing it must be asked with. */
private fun ManifestCatalog.browsable(): Boolean =
    extraRequired.isEmpty() && extra.none { it.isRequired }

private fun typeWord(type: String): String? = when (type) {
    "movie" -> "movies"
    "series" -> "series"
    "anime" -> "anime"
    "tv", "channel" -> "TV"
    else -> null
}

/** "Movies", "Movies and series", "Movies, series and anime"; "and more" for any type with no word of its own. */
private fun forLineOf(types: List<String>): String {
    val words = mutableListOf<String>()
    var more = false
    for (type in types) {
        val word = typeWord(type.trim().lowercase())
        if (word == null) more = true else if (word !in words) words += word
    }
    if (words.isEmpty()) return ""
    if (more) words += "more"
    val line = if (words.size == 1) words.first() else words.dropLast(1).joinToString(", ") + " and " + words.last()
    return line.replaceFirstChar { it.uppercase() }
}

internal fun summarizeAddon(manifest: Manifest): AddonSummary {
    val resources = manifest.resources.mapTo(mutableSetOf()) { it.name }
    val names = mutableListOf<String>()
    val seen = mutableSetOf<String>()
    var count = 0
    for (catalog in manifest.catalogs) {
        if (!catalog.browsable()) continue
        count += 1
        val name = catalog.name.orEmpty().trim().replace(Whitespace, " ")
        if (name.isNotEmpty() && seen.add(name.lowercase())) names += name
    }
    val kinds = buildList {
        // A catalog resource with nothing to browse adds no rows.
        if (count > 0) add(AddonKind.Catalog)
        if ("meta" in resources) add(AddonKind.Meta)
        if ("stream" in resources) add(AddonKind.Stream)
        if ("subtitles" in resources) add(AddonKind.Subtitles)
    }
    return AddonSummary(kinds, forLineOf(manifest.types), names, count)
}

private val Whitespace = Regex("\\s+")

/** Whether [text] is an http(s) URL with a host, as the server's add-on list accepts. */
internal fun isHttpUrl(text: String): Boolean {
    val scheme = text.substringBefore("://", "").lowercase()
    if (scheme != "http" && scheme != "https") return false
    // Read from the text: the parser below fills a missing host with "localhost".
    val authority = text.substringAfter("://").takeWhile { it != '/' && it != '?' && it != '#' }
    val host = authority.substringAfterLast('@').substringBefore(':')
    if (host.isEmpty() || host.any { it.isWhitespace() }) return false
    return try {
        Url(text).host.isNotEmpty()
    } catch (_: Throwable) {
        false
    }
}

private const val ManifestSuffix = "/manifest.json"
private const val InstallScheme = "stremio://"

/**
 * The add-on's own settings page, `{transport}/configure`, when its manifest
 * says it has one and its address is an http(s) manifest URL; null otherwise.
 * Built on the text, not a parsed URL, so a configured address (often with
 * `|` and keys in its path) keeps its exact spelling.
 */
internal fun configureUrl(transportUrl: String?, manifest: Manifest): String? {
    val url = transportUrl ?: return null
    if (manifest.behaviorHints?.configurable != true || !isHttpUrl(url) || !url.endsWith(ManifestSuffix)) return null
    return url.dropLast(ManifestSuffix.length) + "/configure"
}

/** A pasted add-on link as Halo installs it: trimmed, and an install link (`stremio://host/...`) read as the https address it names. */
internal fun addonLinkFromPaste(text: String): String {
    val trimmed = text.trim()
    if (trimmed.startsWith(InstallScheme, ignoreCase = true)) return "https://" + trimmed.substring(InstallScheme.length)
    return trimmed
}

/** The add-on's logo when it is a web address; a logo that is anything else is not loaded. */
internal fun webLogoOf(manifest: Manifest): String? = manifest.logo?.trim()?.takeIf { isHttpUrl(it) }

/** Why a pasted link cannot take an add-on's place. */
internal enum class ReplaceRefusal {
    /** Not an http(s) address (an install link is read as one first). */
    NotALink,

    /** The add-on being changed is no longer in the list. */
    NotInList,

    /** One of the add-ons every list carries: it stays as it is. */
    BuiltIn,

    /** The new address is already another entry of the list. */
    AlreadyInstalled,

    /** The new address is installed for everyone. */
    AlreadyForEveryone,
}

/** The answer of [replaceAddon]: the new list, or why there is none. */
internal sealed interface Replaced {
    data class List(val urls: kotlin.collections.List<String>) : Replaced

    data class Refused(val reason: ReplaceRefusal) : Replaced
}

/**
 * The viewer's own add-on list with [pasted] in place of [oldUrl], keeping its
 * position. [own] is the list as saved, [global] the addresses installed for
 * everyone that this viewer can see, and [builtIn] the add-ons every list
 * carries. The same address as before gives the list back unchanged.
 */
internal fun replaceAddon(
    own: List<String>,
    global: List<String>,
    builtIn: List<String>,
    oldUrl: String,
    pasted: String,
): Replaced {
    val link = addonLinkFromPaste(pasted)
    if (!isHttpUrl(link)) return Replaced.Refused(ReplaceRefusal.NotALink)
    if (oldUrl in builtIn) return Replaced.Refused(ReplaceRefusal.BuiltIn)
    val at = own.indexOf(oldUrl)
    if (at < 0) return Replaced.Refused(ReplaceRefusal.NotInList)
    if (link == oldUrl) return Replaced.List(own)
    if (link in own) return Replaced.Refused(ReplaceRefusal.AlreadyInstalled)
    if (link in global) return Replaced.Refused(ReplaceRefusal.AlreadyForEveryone)
    return Replaced.List(own.toMutableList().also { it[at] = link })
}

/** What the page says when a change of address is refused, as on the desktop. */
internal fun ReplaceRefusal.message(): String = when (this) {
    ReplaceRefusal.NotALink -> "Paste the add-on's new link (it ends in manifest.json)."
    ReplaceRefusal.NotInList -> "This add-on is no longer in your list."
    ReplaceRefusal.BuiltIn -> "Built-in add-ons stay as they are."
    ReplaceRefusal.AlreadyInstalled -> "That add-on is already installed."
    ReplaceRefusal.AlreadyForEveryone -> "That add-on is already installed for everyone."
}
