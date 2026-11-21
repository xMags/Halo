/**
 * TMDB serves every image at named widths under `/t/p/<size>/`, and some
 * addons (AcmeCinema, for one) hand out the `original` upload: often 2000×3000
 * and several megabytes. A card shows it a tenth of that size, and WebView2's
 * fast downscale of such a ratio aliases fine detail into a grainy, pixelated
 * poster, while posters other addons send already near card size look sharp.
 * Asking TMDB for a sized copy fixes both the look and the download.
 */
const TMDB_ORIGINAL = /^(https:\/\/image\.tmdb\.org\/t\/p\/)original\//

/**
 * The URL to draw a card-sized piece of art from: a TMDB `original` image as
 * its [width]-pixel copy (500 covers a card of up to 250 CSS px at twice the
 * pixel density). Any other URL, including TMDB sizes already chosen, is
 * returned as given.
 */
export function cardArtworkUrl(url: string, width = 500): string {
  return url.replace(TMDB_ORIGINAL, `$1w${width}/`)
}

const IMDB_ID = /^tt\d+$/

/**
 * Stremio's own poster for an IMDb title, which is what an addon's catalog
 * falls back on when its art does not load. Addons hand out poster links that
 * are dead (a stale Amazon image) or mangled at the source (AcmeLibrary has
 * served Amazon links with `[redacted]` cut into the image id). Undefined for
 * an id that is not a bare IMDb id, since metahub knows no other kind.
 */
export function metahubPosterUrl(id: string | undefined): string | undefined {
  if (!id || !IMDB_ID.test(id)) return undefined
  return `https://images.metahub.space/poster/medium/${id}/img`
}

/** Stremio's logo for an IMDb title, from the same place; undefined for any other id. */
export function metahubLogoUrl(id: string | undefined): string | undefined {
  if (!id || !IMDB_ID.test(id)) return undefined
  return `https://images.metahub.space/logo/medium/${id}/img`
}
