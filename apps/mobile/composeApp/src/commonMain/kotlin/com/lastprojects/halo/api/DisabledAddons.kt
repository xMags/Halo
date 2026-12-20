package com.lastprojects.halo.api

/**
 * Add-ons the viewer turned off for themselves ([UserSettings.disabledAddons]).
 *
 * Off means Halo does not use the add-on for them at all: no catalogs, title
 * pages, streams or subtitles from it. The list holds entry ids, of add-ons
 * for everyone and of the viewer's own, and syncs with the rest of their
 * settings. The server leaves the add-ons for everyone out of what it asks
 * for this viewer; the apps leave out the ones they ask themselves.
 *
 * Cinemeta and OpenSubtitles are always on: Halo needs them to show titles
 * and subtitles at all. They are matched by manifest id, the same two the
 * server and the desktop app keep on.
 */
internal val AlwaysOnManifestIds: Set<String> = setOf("com.linvo.cinemeta", "org.stremio.opensubtitlesv3")

/** Whether the viewer may not turn this add-on off. */
internal val Manifest.alwaysOn: Boolean get() = id in AlwaysOnManifestIds

/** Whether [disabled] turns off the add-on with entry id [id] and this manifest. */
internal fun isTurnedOff(id: String, manifest: Manifest, disabled: Set<String>): Boolean =
    id in disabled && !manifest.alwaysOn

/** These entries without the ones the viewer turned off. */
internal fun List<AddonEntry>.withoutTurnedOff(disabled: Set<String>): List<AddonEntry> =
    if (disabled.isEmpty()) this else filterNot { isTurnedOff(it.id, it.manifest, disabled) }
