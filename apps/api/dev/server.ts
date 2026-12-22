import { AsyncLocalStorage } from 'node:async_hooks'
import { createReadStream, existsSync, statSync } from 'node:fs'
import { extname, resolve } from 'node:path'
import { Readable } from 'node:stream'
import { serve } from '@hono/node-server'
import { eq } from 'drizzle-orm'
import { safeFetch } from '../src/safeFetch'
import { createApp } from '../src/app'
import { ensureAdminUser } from '../src/bootstrap'
import { createDb, type Db } from '../src/db'
import { globalAddons, libraryItems, userAddons, users, watchStates } from '../src/schema'
import { FIXTURE_ADDONS, FIXTURE_TITLES, fixtureAddonFetch } from './fixtureAddons'
import { withFixtureRules, type FixtureRules } from './fixtureRules'
import { FIXTURE_TMDB_TOKEN, fixtureTmdbFetch, isFixtureTmdbUrl } from './fixtureTmdb'

/**
 * Development server: the real API, wired to canned addons.
 *
 * This exists so client work runs against the actual server rather than a
 * stand-in. Opaque addon ids, hidden-catalog stripping, last-write-wins merges
 * and tombstones are all server behaviour, so a mock of the API would prove
 * only that the client agrees with the mock. Everything here replaces just two
 * things: where addon responses come from, and where the database lives.
 *
 *   pnpm --filter @halo/api dev:fixtures [--port 18790] [--db ./data/dev.sqlite]
 *                                        [--media ./some-video.mp4]
 *                                        [--media-url http://127.0.0.1:18787/media/generated.bin?...]
 *                                        [--plays 3] [--screens 1]
 *
 * Sign in as `admin` / `fixture-pass` in local mode. Storage is in memory by
 * default, so every restart is an identical clean slate — which is what makes
 * assertions about the seeded library and history stable.
 *
 * `--media` serves one video file, and points every canned stream at it, so the
 * path from a catalog row to a playing picture can be exercised without a real
 * addon. It is served beside the API rather than through it: a player follows
 * the URL with no Authorization header, so the route must not be behind auth,
 * and keeping it outside `createApp` means it cannot alter the API under test.
 *
 * `--plays` and `--screens` limit what may play through the server's own
 * sources, as a server with playback rules would (see `fixtureRules.ts`); the
 * canned stream addon is then the server's rather than the user's own.
 *
 * The canned addons are also served over plain HTTP at
 * `/dev/addons/{catalogs,streams,subs,cloud}/manifest.json`, for a client that
 * asks addons directly: Halo without an account asks every addon itself, and
 * an app that sends `ownAddons=device` asks the signed-in user's own. The
 * seeded own addons are installed by those addresses, so the app can reach
 * them; the API answers the same addresses in memory, since its real SSRF
 * guard refuses this machine.
 */

const DEFAULT_PORT = 18790
const ADMIN_PASSWORD = 'fixture-pass'
const MEDIA_PATH = '/dev/media'
const SUBTITLE_PATH = '/dev/subtitle'
const ADDONS_PATH = '/dev/addons'

/**
 * A canned subtitle track, generated rather than stored: it exists so the
 * player's addon-subtitle path can be exercised, and a caption that names its
 * own language is the quickest way to see which result was applied. Served
 * beside the API for the same reason the media route is, since the engine
 * fetches it with no Authorization header.
 */
function subtitleBody(label: string): string {
  const lines: string[] = []
  for (let index = 0; index < 30; index += 1) {
    const start = index * 2
    const stamp = (seconds: number) =>
      `00:00:${String(seconds).padStart(2, '0')},000`
    lines.push(String(index + 1), `${stamp(start)} --> ${stamp(start + 2)}`, `${label} line ${index + 1}`, '')
  }
  return lines.join('\n')
}

// Never a real secret: this server holds no real data and its tokens are only
// ever accepted by itself.
const JWT_SECRET = 'halo-fixture-development-secret-not-for-any-deployment'

/**
 * The origin the current request arrived on, so a generated stream URL names the
 * same host the client already reached — `10.0.2.2` from the Android emulator,
 * `127.0.0.1` from a simulator, a LAN address from a phone. Async-local rather
 * than a module variable because concurrent requests would otherwise hand each
 * other's hosts out.
 */
const requestOrigin = new AsyncLocalStorage<string>()

function main(): void {
  const options = parseArgs(process.argv.slice(2))
  const mediaFile = options.mediaPath ? resolve(options.mediaPath) : null
  if (mediaFile && !existsSync(mediaFile)) throw new Error(`--media file not found: ${mediaFile}`)

  const db = createDb(options.dbPath)
  const origin = (): string => requestOrigin.getStore() ?? `http://127.0.0.1:${options.port}`
  const mediaUrl = (): string | null => {
    if (options.mediaUrl) return options.mediaUrl
    if (!mediaFile) return null
    return `${origin()}${MEDIA_PATH}`
  }
  const subtitleUrl = (id: string): string => `${origin()}${SUBTITLE_PATH}/${id}.srt`
  const addonFetch = fixtureAddonFetch(FIXTURE_ADDONS, mediaUrl, subtitleUrl)
  const localFixtureFetch: typeof fetch = async (input, init) => {
    const href = typeof input === 'string' ? input : input instanceof URL ? input.href : input.url
    if (isFixtureTmdbUrl(href)) return fixtureTmdbFetch(href, init)
    const url = new URL(href)
    if (url.origin === origin() && url.pathname.startsWith(`${SUBTITLE_PATH}/`)) {
      const id = url.pathname.slice(SUBTITLE_PATH.length + 1).replace(/\.srt$/, '')
      return new Response(subtitleBody(id), {
        headers: { 'content-type': 'application/x-subrip; charset=utf-8' },
      })
    }
    // A hosted copy, by whatever host the client used to reach this port.
    if (url.port === String(options.port) && url.pathname.startsWith(`${ADDONS_PATH}/`)) {
      return hostedAddonResponse(url, addonFetch)
    }
    return addonFetch(input, init)
  }
  const app = createApp({
    db,
    auth: { mode: 'local', jwtSecret: JWT_SECRET },
    corsOrigins: ['http://localhost:5173'],
    // Passthrough reaches real addons over the network for manual work; the
    // guard is the real one either way, which is why a fixture addon cannot
    // simply be hosted on this machine.
    safeFetch: options.passthrough ? safeFetch : localFixtureFetch,
    // Canned TMDB answers its own token; passthrough asks the real one, so it
    // needs a real token from the environment (people search is off without).
    ...(options.passthrough
      ? process.env.TMDB_READ_TOKEN
        ? { tmdbReadToken: process.env.TMDB_READ_TOKEN }
        : {}
      : { tmdbReadToken: FIXTURE_TMDB_TOKEN }),
  })

  ensureAdminUser(db, ADMIN_PASSWORD)
  const adminId = db.select({ id: users.id }).from(users).where(eq(users.username, 'admin')).get()?.id
  if (!adminId) throw new Error('admin user missing after bootstrap')
  const isLimited = options.rules.plays !== null || options.rules.screens !== null
  if (!options.passthrough) seedAddons(db, adminId, `http://127.0.0.1:${options.port}${ADDONS_PATH}`, isLimited)
  seedContent(db, adminId)

  const api = withFixtureRules(options.rules, (request) => app.fetch(request))
  const handler = (request: Request): Response | Promise<Response> => {
    const url = new URL(request.url)
    if (mediaFile && url.pathname === MEDIA_PATH) return mediaResponse(request, mediaFile)
    if (url.pathname.startsWith(`${SUBTITLE_PATH}/`)) {
      const id = url.pathname.slice(SUBTITLE_PATH.length + 1).replace(/\.srt$/, '')
      return new Response(subtitleBody(id), {
        headers: { 'content-type': 'application/x-subrip; charset=utf-8' },
      })
    }
    if (url.pathname.startsWith(`${ADDONS_PATH}/`)) {
      return requestOrigin.run(url.origin, () => hostedAddonResponse(url, localFixtureFetch))
    }
    return requestOrigin.run(url.origin, () => api(request))
  }

  serve({ fetch: handler, port: options.port }, (info) => {
    console.log(`halo fixture api on :${info.port}`)
    console.log(`  sign in     admin / ${ADMIN_PASSWORD}`)
    console.log(`  storage     ${options.dbPath === ':memory:' ? 'in memory (resets on restart)' : options.dbPath}`)
    console.log(`  addons      ${options.passthrough ? 'real, over the network' : 'canned'}`)
    console.log(`  people      ${options.passthrough ? (process.env.TMDB_READ_TOKEN ? 'real TMDB' : 'off (no TMDB_READ_TOKEN)') : 'canned TMDB (see dev/fixtureTmdb.ts)'}`)
    const mediaDescription = options.mediaUrl
      ? 'external fixture URL enabled'
      : mediaFile
        ? `${mediaFile} at ${MEDIA_PATH}`
        : 'none (stream URLs are unreachable)'
    console.log(`  media       ${mediaDescription}`)
    console.log(`  addons/http http://127.0.0.1:${info.port}${ADDONS_PATH}/{${FIXTURE_ADDONS.map(hostedAddonName).join(',')}}/manifest.json`)
    console.log(`  android     adb reverse tcp:${info.port} tcp:${info.port}`)
  })
}

/** A canned addon's name in its hosted URL: the first label of its fixture host. */
function hostedAddonName(addon: { base: string }): string {
  return new URL(addon.base).hostname.split('.')[0]!
}

/**
 * Answers `/dev/addons/{name}/...` as the canned addon `name` answers its own
 * URLs, so media and subtitle URLs in the answers name the host the client
 * reached.
 */
function hostedAddonResponse(url: URL, addonFetch: typeof fetch): Response | Promise<Response> {
  const rest = url.pathname.slice(ADDONS_PATH.length + 1)
  const slash = rest.indexOf('/')
  const addon = slash < 0 ? undefined : FIXTURE_ADDONS.find((entry) => hostedAddonName(entry) === rest.slice(0, slash))
  if (!addon) {
    return new Response(JSON.stringify({ error: 'no such addon' }), {
      status: 404,
      headers: { 'content-type': 'application/json' },
    })
  }
  return addonFetch(`${addon.base}${rest.slice(slash)}${url.search}`)
}

interface Options {
  port: number
  dbPath: string
  passthrough: boolean
  /** Video file every canned stream points at; null leaves them unreachable. */
  mediaPath: string | null
  /** External fixture source. Never printed because a real source may contain credentials. */
  mediaUrl: string | null
  rules: FixtureRules
}

function parseArgs(argv: string[]): Options {
  const options: Options = {
    port: DEFAULT_PORT,
    dbPath: ':memory:',
    passthrough: false,
    mediaPath: null,
    mediaUrl: null,
    rules: { plays: null, screens: null },
  }
  for (let index = 0; index < argv.length; index += 1) {
    const flag = argv[index]
    if (flag === '--port') options.port = Number(argv[++index])
    else if (flag === '--db') options.dbPath = argv[++index] ?? ':memory:'
    else if (flag === '--passthrough') options.passthrough = true
    else if (flag === '--media') options.mediaPath = argv[++index] ?? null
    else if (flag === '--media-url') options.mediaUrl = argv[++index] ?? null
    else if (flag === '--plays') options.rules.plays = parseCount(flag, argv[++index])
    else if (flag === '--screens') options.rules.screens = parseCount(flag, argv[++index])
    else throw new Error(
      `unknown argument ${flag} (expected --port, --db, --passthrough, --media, --media-url, --plays or --screens)`,
    )
  }
  if (!Number.isInteger(options.port) || options.port <= 0) throw new Error('--port must be a positive integer')
  if (options.mediaPath === null && argv.includes('--media')) throw new Error('--media needs a file path')
  if (options.mediaUrl === null && argv.includes('--media-url')) throw new Error('--media-url needs a URL')
  if (options.mediaPath && options.mediaUrl) throw new Error('--media and --media-url are mutually exclusive')
  if (options.mediaUrl) {
    const url = new URL(options.mediaUrl)
    if (url.protocol !== 'http:' && url.protocol !== 'https:') {
      throw new Error('--media-url must use HTTP or HTTPS')
    }
  }
  return options
}

function parseCount(flag: string, text: string | undefined): number {
  const count = Number(text)
  if (!text || !Number.isInteger(count) || count < 0) throw new Error(`${flag} needs a whole number`)
  return count
}

/**
 * One file, with byte ranges — the part that matters, because a player seeks by
 * asking for them and a server that ignores `Range` looks like a stream that
 * cannot be scrubbed.
 */
function mediaResponse(request: Request, file: string): Response {
  const size = statSync(file).size
  const headers = new Headers({ 'content-type': mediaType(file), 'accept-ranges': 'bytes' })
  const header = request.headers.get('range')
  const range = header ? parseRange(header, size) : null

  if (header && !range) {
    headers.set('content-range', `bytes */${size}`)
    return new Response(null, { status: 416, headers })
  }

  const start = range?.start ?? 0
  const end = range?.end ?? size - 1
  headers.set('content-length', String(end - start + 1))
  if (range) headers.set('content-range', `bytes ${start}-${end}/${size}`)

  const status = range ? 206 : 200
  // A HEAD must not carry a body, and opening a read stream for one leaks a
  // file descriptor no one drains.
  if (request.method === 'HEAD') return new Response(null, { status, headers })
  const body = Readable.toWeb(createReadStream(file, { start, end })) as unknown as ReadableStream
  return new Response(body, { status, headers })
}

/** `bytes=0-`, `bytes=100-199`, `bytes=-500`; anything else is unsatisfiable. */
function parseRange(header: string, size: number): { start: number; end: number } | null {
  const match = /^bytes=(\d*)-(\d*)$/.exec(header.trim())
  if (!match || size === 0) return null
  const [, rawStart, rawEnd] = match
  if (!rawStart && !rawEnd) return null

  if (!rawStart) {
    const suffix = Number(rawEnd)
    if (suffix <= 0) return null
    return { start: Math.max(0, size - suffix), end: size - 1 }
  }
  const start = Number(rawStart)
  const end = rawEnd ? Math.min(Number(rawEnd), size - 1) : size - 1
  if (start > end || start >= size) return null
  return { start, end }
}

function mediaType(file: string): string {
  switch (extname(file).toLowerCase()) {
    case '.mkv':
      return 'video/x-matroska'
    case '.webm':
      return 'video/webm'
    case '.mp4':
    case '.m4v':
      return 'video/mp4'
    default:
      return 'application/octet-stream'
  }
}

/**
 * Installs the canned addons directly rather than through `PUT /addons`, so the
 * opaque ids are fixed strings that a test can name. The route's own
 * manifest-fetching path stays exercised by adding an addon from the settings
 * screen, which the fixture fetch answers like any other.
 *
 * One is global and one hides its catalogs, so both splits and the
 * hidden-catalog flag are present from the first request. The user's own are
 * installed by their hosted addresses under `hosted`, which the app can reach
 * when it asks them itself; the global one keeps its fixture host, which only
 * the API asks.
 */
function seedAddons(db: Db, userId: string, hosted: string, serverOwnsStreams: boolean): void {
  const now = Date.now()
  const [catalogs, streams, subs, cloud] = FIXTURE_ADDONS
  db.insert(globalAddons)
    .values({
      transportUrl: `${catalogs!.base}/manifest.json`,
      id: catalogs!.entryId,
      manifest: catalogs!.manifest,
      position: 0,
      hideCatalogs: false,
      addedAt: now,
    })
    .onConflictDoNothing()
    .run()
  if (serverOwnsStreams) {
    db.insert(globalAddons)
      .values({
        transportUrl: `${streams!.base}/manifest.json`,
        id: streams!.entryId,
        manifest: streams!.manifest,
        position: 1,
        hideCatalogs: false,
        addedAt: now,
      })
      .onConflictDoNothing()
      .run()
  }
  const ownStreams = serverOwnsStreams ? [] : [
    {
      userId,
      transportUrl: `${hosted}/${hostedAddonName(streams!)}/manifest.json`,
      id: streams!.entryId,
      manifest: streams!.manifest,
      position: 0,
      hideCatalogs: false,
      addedAt: now,
    },
  ]
  db.insert(userAddons)
    .values([
      ...ownStreams,
      {
        userId,
        transportUrl: `${hosted}/${hostedAddonName(subs!)}/manifest.json`,
        id: subs!.entryId,
        manifest: subs!.manifest,
        position: 1,
        hideCatalogs: false,
        addedAt: now,
      },
      {
        userId,
        transportUrl: `${hosted}/${hostedAddonName(cloud!)}/manifest.json`,
        id: cloud!.entryId,
        manifest: cloud!.manifest,
        position: 2,
        // Installed already hidden: its catalogs must reach clients stripped.
        hideCatalogs: true,
        addedAt: now,
      },
    ])
    .onConflictDoNothing()
    .run()
}

const MINUTE = 60_000

/**
 * A saved library and some playback history, so the personal shelves have
 * something in them before anything is watched.
 *
 * The progress values are chosen to land on either side of the rules the home
 * screen applies: one mid-way title to resume, one barely started, one past the
 * point where a title counts as finished, and one explicitly watched.
 */
function seedContent(db: Db, userId: string): void {
  const now = Date.now()
  const poster = FIXTURE_TITLES.poster
  db.insert(libraryItems)
    .values([
      libraryRow(userId, 'movie', 'tt0133093', 'The Matrix', now - 30 * MINUTE),
      libraryRow(userId, 'series', 'tt0903747', 'Breaking Bad', now - 20 * MINUTE),
      libraryRow(userId, 'movie', 'tt1375666', 'Inception', now - 10 * MINUTE),
      // A tombstone, which must stay out of every shelf and every grid.
      { ...libraryRow(userId, 'movie', 'tt0068646', 'The Godfather', now - 90 * MINUTE), removedAt: now - MINUTE },
    ])
    .onConflictDoNothing()
    .run()

  db.insert(watchStates)
    .values([
      {
        userId,
        videoId: 'tt0903747:1:3',
        itemId: 'series:tt0903747',
        positionSec: 1_320,
        durationSec: 2_940,
        watched: false,
        name: 'Breaking Bad',
        poster: poster('tt0903747'),
        updatedAt: now - 5 * MINUTE,
      },
      {
        videoId: 'tt0133093',
        userId,
        itemId: 'movie:tt0133093',
        positionSec: 2_100,
        durationSec: 8_160,
        watched: false,
        name: 'The Matrix',
        poster: poster('tt0133093'),
        updatedAt: now - 15 * MINUTE,
      },
      {
        userId,
        videoId: 'tt1375666',
        itemId: 'movie:tt1375666',
        positionSec: 8_880,
        durationSec: 8_880,
        watched: true,
        name: 'Inception',
        poster: poster('tt1375666'),
        updatedAt: now - 45 * MINUTE,
      },
      {
        userId,
        videoId: 'tt0944947:1:1',
        itemId: 'series:tt0944947',
        // Past the resumable ceiling without being marked watched: history, not
        // something to offer resuming.
        positionSec: 3_540,
        durationSec: 3_600,
        watched: false,
        name: 'Game of Thrones',
        poster: poster('tt0944947'),
        updatedAt: now - 60 * MINUTE,
      },
    ])
    .onConflictDoNothing()
    .run()
}

function libraryRow(userId: string, type: string, metaId: string, name: string, addedAt: number) {
  return {
    userId,
    id: `${type}:${metaId}`,
    type,
    name,
    poster: FIXTURE_TITLES.poster(metaId),
    addedAt,
    removedAt: null,
    updatedAt: addedAt,
  }
}

main()
