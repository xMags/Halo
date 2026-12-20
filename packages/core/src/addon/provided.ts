/**
 * Add-ons another installed add-on already answers for.
 *
 * An add-on may list, in its manifest, the add-ons it asks on the viewer's
 * behalf: `providedAddons: [{ id, transportUrlSha256 }]`, where
 * `transportUrlSha256` is the lowercase hex SHA-256 of that add-on's manifest
 * address (the address itself can carry the owner's keys, so only its digest
 * is published). A home media server that passes Cinemeta, OpenSubtitles and
 * TMDB on to Halo lists them there.
 *
 * Halo without an account then treats the viewer's own copy of such an add-on
 * as the API treats a personal copy of a global one (`providedGlobally`): it
 * is left out of resolution, catalogs and Home, stays installed, and comes
 * back into use as soon as nothing in use provides it any more.
 *
 * The rule, held to `test/vectors/provided-addons.json` in all three ports:
 * - Only an add-on in use provides: one the viewer turned off provides nothing.
 * - Only well-formed entries count: an object whose `transportUrlSha256` is 64
 *   hex characters, compared case-insensitively; at most the first
 *   `MAX_PROVIDED_ENTRIES` entries are read.
 * - An add-on that itself lists provided add-ons is never left out, so two
 *   that list each other cannot both disappear.
 * - The address is matched exactly as stored, never normalised: the same
 *   add-on installed with different configuration answers differently.
 * - Each left-out add-on names the first add-on, in installed order, that
 *   provides it.
 */

export const MAX_PROVIDED_ENTRIES = 100

const DIGEST = /^[0-9a-f]{64}$/

export interface ProvidingCandidate {
  id: string
  transportUrl: string
  manifest: { name?: unknown; providedAddons?: unknown }
  /** The viewer turned it off. */
  turnedOff?: boolean
}

/** The digests an add-on says it provides, lowercased, from its well-formed entries only. */
export function providedDigests(manifest: { providedAddons?: unknown }): Set<string> {
  const digests = new Set<string>()
  const list = manifest.providedAddons
  if (!Array.isArray(list)) return digests
  for (const item of list.slice(0, MAX_PROVIDED_ENTRIES)) {
    if (typeof item !== 'object' || item === null || Array.isArray(item)) continue
    const digest = (item as { transportUrlSha256?: unknown }).transportUrlSha256
    if (typeof digest !== 'string') continue
    const lower = digest.toLowerCase()
    if (DIGEST.test(lower)) digests.add(lower)
  }
  return digests
}

/** Lowercase hex SHA-256 of the address's UTF-8 bytes. */
export async function transportUrlDigest(transportUrl: string): Promise<string> {
  const bytes = await globalThis.crypto.subtle.digest('SHA-256', new TextEncoder().encode(transportUrl))
  return Array.from(new Uint8Array(bytes), (b) => b.toString(16).padStart(2, '0')).join('')
}

/**
 * For each installed add-on another one in use provides: its id, mapped to the
 * providing add-on's id. Add-ons missing from the map are in use as usual
 * (unless turned off, which the caller decides).
 */
export async function providedAddons(addons: readonly ProvidingCandidate[]): Promise<Map<string, string>> {
  const providers: Array<{ id: string; digests: Set<string> }> = []
  for (const addon of addons) {
    if (addon.turnedOff) continue
    const digests = providedDigests(addon.manifest)
    if (digests.size > 0) providers.push({ id: addon.id, digests })
  }
  const provided = new Map<string, string>()
  if (providers.length === 0) return provided
  for (const addon of addons) {
    if (providedDigests(addon.manifest).size > 0) continue
    const digest = await transportUrlDigest(addon.transportUrl)
    const by = providers.find((p) => p.id !== addon.id && p.digests.has(digest))
    if (by) provided.set(addon.id, by.id)
  }
  return provided
}
