import { and, eq, isNotNull, isNull, notInArray, sql } from 'drizzle-orm'
import { Hono, type Context } from 'hono'
import { cors } from 'hono/cors'
import { z } from 'zod'
import {
  catalogExtraProblem,
  createTmdbClient,
  lookupAnswer,
  peopleSearchAnswer,
  personAnswer,
  type RouteAnswer,
  fetchCatalog,
  fetchManifests,
  MAX_BINGE_GROUP_LENGTH,
  MAX_LINE_MBPS,
  MAX_RUNTIME_SECONDS,
  MAX_SCREEN_HEIGHT,
  rankStreamResults,
  resolveMetaWithCast,
  resolveNextEpisode,
  resolveStreams,
  resolveSubtitles,
  RESOLVE_TIMEOUT_MS,
  subtitleQueryProblem,
  type AddonEntry,
  type LibraryItem,
  type Manifest,
  type ResolveContext,
  type WatchState,
} from '@halo/core'
import { randomUUID } from 'node:crypto'
import {
  adminOnly,
  authMiddleware,
  hashPassword,
  issueLocalToken,
  LoginRateLimiter,
  OIDC_SCOPES,
  SESSION_ABSOLUTE_DAYS,
  verifyPassword,
  type AuthModeConfig,
  type AuthVariables,
} from './auth'
import type { Db } from './db'
import { globalAddons, libraryItems, userAddons, users, userSettings, watchStates } from './schema'
import { logAddonFailure, type AddonFailureLogger } from './addonResolution'
import { ProxyTargetError } from './proxyGuard'
import { DEVICE_CODE_TTL_MS, DEVICE_POLL_INTERVAL_SEC, DeviceSignInStore, formatUserCode, normalizeUserCode } from './deviceSignIn'
import { DEVICE_PAGE_HEADERS, approvalPage, resultPage } from './deviceSignInPage'
import { limitAnswers } from './limitAnswers'
import { WindowRateLimiter } from './rateLimit'
import { safeFetch } from './safeFetch'

export interface AppConfig {
  db: Db
  auth: AuthModeConfig
  corsOrigins: string[]
  /**
   * SSRF-guarded fetch used for all server-side addon traffic (manifest
   * resolution and the resolution endpoints). Injectable so tests can supply
   * fake responses without real network or DNS. Defaults to the module `safeFetch`.
   */
  safeFetch?: typeof fetch
  /** Structured failure sink. Events are constructed from a fixed safe field allowlist. */
  addonFailureLogger?: AddonFailureLogger
  /**
   * TMDB read token for people search, person pages and id lookups. Without
   * it those routes answer 404 `not_available` and `/capabilities` says so.
   * TMDB is reached through `safeFetch`, so tests and the fixture server can
   * answer for it.
   */
  tmdbReadToken?: string
}

/** People and lookup requests one account may make a minute, together: each can cost several TMDB calls on the shared token. */
const PEOPLE_REQUESTS_PER_MINUTE = 60

/** The most one addon answer or proxied file may hold. Large catalogues come to a few hundred KB. */
const MAX_ANSWER_BYTES = 4 * 1024 * 1024

/** Manifests have a lower limit, because an account can have a whole list of them read at once. */
const MAX_MANIFEST_BYTES = 1024 * 1024

/** Files one account may fetch through /addon-proxy a minute. The apps use it for a title's subtitles. */
const PROXIED_FILES_PER_MINUTE = 120

/** For a whole proxied file, so one sent slowly on purpose can't hold a connection open. */
const PROXIED_FILE_TIMEOUT_MS = 30_000

// Constant scrypt work on unknown usernames too, so a missing user can't be
// distinguished from a wrong password by response timing.
const TIMING_DECOY = hashPassword('halo-timing-decoy')

// Login is open to anyone, and every attempt costs a password hash and a
// rate-limiter entry keyed by the username: both inputs are bounded so one
// request cannot be made arbitrarily expensive to hash or to remember.
const MAX_USERNAME_LENGTH = 64
const MAX_PASSWORD_LENGTH = 1024

const loginSchema = z.object({
  username: z.string().min(1).max(MAX_USERNAME_LENGTH),
  password: z.string().min(1).max(MAX_PASSWORD_LENGTH),
})
const deviceTokenSchema = z.object({ device_code: z.string().min(1).max(256) })
const deviceApproveSchema = z.object({
  code: z.string().max(32),
  username: z.string().min(1).max(MAX_USERNAME_LENGTH),
  password: z.string().min(1).max(MAX_PASSWORD_LENGTH),
  decision: z.enum(['approve', 'deny']),
})

/**
 * The caller's address as the socket sees it, for per-address limits. Not a
 * forwarded header, which any caller could set; behind a reverse proxy every
 * caller shares the proxy's address, which only makes the limit stricter.
 */
function clientAddress(c: Context): string {
  const env = c.env as { incoming?: { socket?: { remoteAddress?: string } } } | undefined
  return env?.incoming?.socket?.remoteAddress ?? 'unknown'
}

const passwordChangeSchema = z.object({
  current: z.string().min(1).max(MAX_PASSWORD_LENGTH),
  next: z.string().min(8).max(MAX_PASSWORD_LENGTH),
})
const createUserSchema = z.object({
  username: z
    .string()
    .min(1)
    .max(32)
    .regex(/^[a-zA-Z0-9_-]+$/)
    .transform((s) => s.toLowerCase()),
  password: z.string().min(8).max(MAX_PASSWORD_LENGTH),
  isAdmin: z.boolean().optional(),
})

// Client sends only transport URLs (array order = priority; the server derives
// positions from it). Manifests are always fetched and stored server-side, so a
// client can never inject a forged manifest.
const addonUrlsSchema = z
  .array(z.string().url())
  .max(50)
  .superRefine((urls, ctx) => {
    const seen = new Set<string>()
    for (const url of urls) {
      if (seen.has(url)) {
        ctx.addIssue({ code: z.ZodIssueCode.custom, message: `duplicate transportUrl: ${url}` })
      }
      seen.add(url)
    }
  })

const librarySchema = z.array(
  z.object({
    id: z.string().min(1),
    type: z.string().min(1),
    name: z.string().min(1),
    poster: z.string().url().optional(),
    addedAt: z.number().int().positive(),
    removedAt: z.number().int().positive().optional(),
    updatedAt: z.number().int().positive(),
  }),
)

// Known fields validated, unknown fields pass through so older servers don't
// strip newer clients' settings.
const settingsSchema = z.object({
  value: z
    .object({
      preferredAudioLang: z.string().max(8).optional(),
      preferredSubtitleLang: z.string().max(8).optional(),
      videoFitMode: z.enum(['cover', 'contain']).optional(),
      subtitleScalePercent: z.number().int().min(50).max(200).optional(),
      subtitleFontFamily: z.string().min(1).max(64).optional(),
      subtitleOutline: z.enum(['none', 'thin', 'normal', 'thick']).optional(),
      subtitleShadow: z.boolean().optional(),
      playbackRate: z.number().min(0.25).max(4).optional(),
      autoplayNextEpisode: z.boolean().optional(),
      catalogLanguage: z.string().min(1).max(64).optional(),
    })
    .passthrough(),
  updatedAt: z.number().int().positive(),
})

const watchStatesSchema = z.array(
  z.object({
    videoId: z.string().min(1),
    itemId: z.string().min(1),
    positionSec: z.number().min(0),
    durationSec: z.number().min(0),
    watched: z.boolean(),
    name: z.string().min(1).max(512).optional(),
    poster: z.string().url().optional(),
    removedAt: z.number().int().positive().optional(),
    updatedAt: z.number().int().positive(),
  }),
)

const addonPatchSchema = z.object({ hideCatalogs: z.boolean() })

/**
 * One optional numeric query value: plain decimal digits only (no sign,
 * exponent, hex or blank), within `max`. Missing reads as unknown (0).
 */
const rankingNumber = (max: number) =>
  z
    .string()
    .max(24)
    .regex(/^\d+(\.\d+)?$/)
    .transform(Number)
    .pipe(z.number().finite().min(0).max(max))
    .optional()
    .transform((value) => value ?? 0)

const streamRankingQuerySchema = z.object({
  lineMbps: rankingNumber(MAX_LINE_MBPS),
  // Retired: older apps still send it, so it is checked as before, but
  // nothing ranks by the screen any more.
  screenHeight: rankingNumber(MAX_SCREEN_HEIGHT),
  runtimeSeconds: rankingNumber(MAX_RUNTIME_SECONDS),
})

/**
 * A synced row's `updatedAt` may not be later than this server's clock. Sync
 * keeps whichever write is newest by the client's own timestamp, so a device
 * whose clock runs a day fast would otherwise win every conflict until real
 * time caught up, with every other device's changes silently dropped. A
 * timestamp from the future is pulled back to now: the fast device still
 * syncs, its next write is still newer than its last, and a write that
 * arrives after it, from a device with the right time, wins as it should.
 * (With any allowance at all, that later write would lose for as long as the
 * allowance.) Timestamps in the past are left alone: a report queued offline
 * must lose to what happened since.
 */
/** Tries of one addon-list save that keeps losing a race with another before it gives up. */
const ADDON_SAVE_ATTEMPTS = 3

/** Thrown inside an addon-list transaction to roll it back: a URL it kept was removed meanwhile. */
class AddonListChanged extends Error {}

function latestAcceptedTimestamp(): number {
  return Date.now()
}

export function createApp(config: AppConfig) {
  const { db } = config
  const unlimitedFetch = config.safeFetch ?? safeFetch
  const doSafeFetch = limitAnswers(unlimitedFetch, MAX_ANSWER_BYTES)
  const writeAddonFailure: AddonFailureLogger = config.addonFailureLogger ?? ((event) => console.warn('[addon-resolution]', event))
  const resolveContext: ResolveContext = {
    fetch: doSafeFetch,
    timeoutMs: RESOLVE_TIMEOUT_MS,
    onFailure: (route, error, durationMs) => logAddonFailure(writeAddonFailure, route, error, durationMs),
  }
  // Bounded like every other addon request: without a budget, one URL that
  // accepts the connection and never answers holds the save open for good.
  const manifestFetch = { fetch: limitAnswers(unlimitedFetch, MAX_MANIFEST_BYTES), timeoutMs: RESOLVE_TIMEOUT_MS }

  /**
   * The shared half of both addon-list saves: fetches the manifests of the
   * URLs not installed yet, then hands them to `commit`, one transaction.
   * The fetch is awaited outside it, so another save may remove a URL read
   * as installed meanwhile; `commit` throws AddonListChanged then, and the
   * save starts over from a fresh read, so a list that keeps the URL
   * installs it anew instead of dropping it. Saves that keep racing give up
   * with a 409 and leave the list as the other save made it.
   */
  async function saveAddonList<Row>(
    urls: readonly string[],
    installed: () => ReadonlySet<string>,
    commit: (fetched: ReadonlyMap<string, Manifest>, now: number) => Row[],
  ): Promise<{ rows: Row[] } | { error: string; status: 400 | 409 }> {
    for (let attempt = 0; attempt < ADDON_SAVE_ATTEMPTS; attempt++) {
      const existing = installed()
      const resolved = await fetchManifests(urls.filter((u) => !existing.has(u)), manifestFetch)
      if ('error' in resolved) return { error: resolved.error, status: 400 }
      const fetched = new Map(resolved.entries.map((e) => [e.transportUrl, e.manifest]))
      try {
        return { rows: commit(fetched, Date.now()) }
      } catch (err) {
        if (!(err instanceof AddonListChanged)) throw err
      }
    }
    return { error: 'the addon list changed while it was being saved; try again', status: 409 }
  }
  const tmdb = config.tmdbReadToken
    ? createTmdbClient({ credential: { kind: 'readToken', value: config.tmdbReadToken }, fetch: doSafeFetch })
    : null
  const peopleLimiter = new WindowRateLimiter(PEOPLE_REQUESTS_PER_MINUTE, 60_000)
  const proxiedFileLimiter = new WindowRateLimiter(PROXIED_FILES_PER_MINUTE, 60_000)
  const logUpstream = (where: string, failure: string): void => console.warn(`[halo-upstream] ${where}: ${failure}`)
  const app = new Hono()

  app.use(
    '*',
    cors({
      origin: config.corsOrigins,
      allowHeaders: ['Authorization', 'Content-Type'],
      allowMethods: ['GET', 'PUT', 'POST', 'DELETE', 'OPTIONS'],
    }),
  )

  app.get('/health', (c) => c.json({ ok: true }))

  // Public discovery for clients: how this deployment authenticates. In OIDC
  // mode the server is the single source of OAuth config, so the app binary
  // ships none of it — pointing the app at a server is all the setup there is.
  // In local mode the app knows to show a username/password form instead.
  app.get('/auth/config', (c) =>
    config.auth.mode === 'oidc'
      ? c.json({ mode: 'oidc', issuer: config.auth.issuer, clientId: config.auth.clientId, scopes: OIDC_SCOPES })
      : c.json({ mode: 'local', deviceSignIn: true }),
  )

  const authed = new Hono<{ Variables: AuthVariables }>()
  authed.use('*', authMiddleware(config.auth, db))

  // The authenticated user, incl. admin status (computed per request in both
  // modes — OIDC groups claim / local is_admin column). Clients read this to
  // decide whether to show admin-only UI; the server still enforces adminOnly
  // on every mutation, so this is a display hint, never a trust boundary.
  authed.get('/auth/me', (c) => c.json(c.get('user')))

  // Local-accounts routes. Mounted only in local mode so an OIDC deployment
  // exposes no password surface at all.
  if (config.auth.mode === 'local') {
    const { jwtSecret } = config.auth
    const loginLimiter = new LoginRateLimiter()

    app.post('/auth/login', async (c) => {
      const body = loginSchema.safeParse(await c.req.json().catch(() => null))
      if (!body.success) return c.json({ error: 'username and password required' }, 400)
      const { username, password } = body.data
      if (loginLimiter.isBlocked(username)) {
        return c.json({ error: 'too many attempts, try again later' }, 429)
      }
      // Local rows only: after an OIDC→local mode switch, a leftover IdP row
      // could share the username, and usernames are only unique among local
      // accounts — matching a credential-less row would break login.
      const row = db
        .select()
        .from(users)
        .where(and(eq(users.username, username.toLowerCase()), isNotNull(users.passwordHash)))
        .get()
      // Same generic failure whether the user exists or the password is wrong —
      // and constant hashing work in every case.
      const ok = verifyPassword(password, row?.passwordHash ?? TIMING_DECOY) && !!row
      if (!ok) {
        loginLimiter.recordFailure(username)
        return c.json({ error: 'invalid credentials' }, 401)
      }
      loginLimiter.reset(username)
      return c.json(await issueLocalToken(jwtSecret, row!.id, Math.floor(Date.now() / 1000)))
    })

    // Signing in on a TV: the TV shows a code, the viewer approves it on a
    // phone at /auth/device with their username and password, and the TV
    // polls /auth/device/token until the session is ready (see deviceSignIn.ts).
    const deviceGrants = new DeviceSignInStore()
    const deviceStartLimiter = new WindowRateLimiter(10, 10 * 60_000)
    const devicePollLimiter = new WindowRateLimiter(60, 60_000)
    const deviceApproveLimiter = new WindowRateLimiter(30, 10 * 60_000)
    const noStore = (c: Context) => {
      for (const [name, value] of Object.entries(DEVICE_PAGE_HEADERS)) c.header(name, value)
    }
    const deviceError = (c: Context, error: string, status: 400 | 429 | 503 = 400) => {
      noStore(c)
      return c.json({ error }, status)
    }

    app.post('/auth/device/start', (c) => {
      const wait = deviceStartLimiter.take(clientAddress(c))
      if (wait !== null) {
        c.header('Retry-After', String(wait))
        return deviceError(c, 'rate_limited', 429)
      }
      const started = deviceGrants.start()
      if (!started) return deviceError(c, 'temporarily_unavailable', 503)
      const page = new URL('/auth/device', c.req.url)
      noStore(c)
      return c.json({
        device_code: started.deviceCode,
        user_code: formatUserCode(started.userCode),
        verification_uri: page.toString(),
        verification_uri_complete: `${page}?code=${started.userCode}`,
        expires_in: DEVICE_CODE_TTL_MS / 1000,
        interval: DEVICE_POLL_INTERVAL_SEC,
      })
    })

    app.post('/auth/device/token', async (c) => {
      if (devicePollLimiter.take(clientAddress(c)) !== null) return deviceError(c, 'slow_down')
      const body = deviceTokenSchema.safeParse(await c.req.json().catch(() => null))
      if (!body.success) return deviceError(c, 'invalid_request')
      const answer = deviceGrants.poll(body.data.device_code)
      switch (answer.status) {
        case 'pending':
          return deviceError(c, 'authorization_pending')
        case 'slow_down':
          return deviceError(c, 'slow_down')
        case 'denied':
          return deviceError(c, 'access_denied')
        case 'expired':
          return deviceError(c, 'expired_token')
        case 'unknown':
          return deviceError(c, 'invalid_grant')
      }
      // The account may have been deleted since it approved.
      const row = db.select({ id: users.id }).from(users).where(eq(users.id, answer.userId)).get()
      if (!row) return deviceError(c, 'access_denied')
      noStore(c)
      return c.json(await issueLocalToken(jwtSecret, row.id, Math.floor(Date.now() / 1000)))
    })

    app.get('/auth/device', (c) => {
      for (const [name, value] of Object.entries(DEVICE_PAGE_HEADERS)) c.header(name, value)
      // Opening the page never decides anything: it only fills in the code.
      return c.html(approvalPage(normalizeUserCode(c.req.query('code') ?? '') ?? ''))
    })

    app.post('/auth/device/approve', async (c) => {
      for (const [name, value] of Object.entries(DEVICE_PAGE_HEADERS)) c.header(name, value)
      const form = deviceApproveSchema.safeParse(await c.req.parseBody().catch(() => null))
      if (!form.success) {
        return c.html(approvalPage('', { kind: 'error', text: 'Enter the code on your TV, your username and your password.' }), 400)
      }
      const { username, password, decision } = form.data
      const code = normalizeUserCode(form.data.code)
      if (deviceApproveLimiter.take(clientAddress(c)) !== null || loginLimiter.isBlocked(username)) {
        return c.html(approvalPage(code ?? '', { kind: 'error', text: 'Too many attempts. Try again later.' }), 429)
      }
      // The same check as /auth/login, with the same constant hashing work.
      const row = db
        .select()
        .from(users)
        .where(and(eq(users.username, username.toLowerCase()), isNotNull(users.passwordHash)))
        .get()
      const ok = verifyPassword(password, row?.passwordHash ?? TIMING_DECOY) && !!row
      if (!ok) {
        loginLimiter.recordFailure(username)
        return c.html(approvalPage(code ?? '', { kind: 'error', text: 'Wrong username or password.' }), 401)
      }
      loginLimiter.reset(username)
      if (!code || !deviceGrants.decide(code, decision === 'approve' ? row!.id : null)) {
        return c.html(
          approvalPage('', { kind: 'error', text: 'That code has expired or was already used. Get a new code on your TV.' }),
          404,
        )
      }
      return c.html(resultPage(decision === 'approve'))
    })

    // Sliding refresh: a still-valid token buys a fresh 30-day one, so active
    // devices never re-login. auth_time carries through unchanged, enforcing
    // the absolute cap — past it the session is definitively dead and the 401
    // tells the client to sign out (same semantics as OIDC invalid_grant).
    authed.post('/auth/refresh', async (c) => {
      const claims = c.get('localToken')!
      const ageSec = Math.floor(Date.now() / 1000) - claims.authTime
      if (ageSec > SESSION_ABSOLUTE_DAYS * 86400) return c.json({ error: 'session expired' }, 401)
      return c.json(await issueLocalToken(jwtSecret, claims.sub, claims.authTime))
    })

    authed.post('/auth/password', async (c) => {
      const body = passwordChangeSchema.safeParse(await c.req.json().catch(() => null))
      if (!body.success) return c.json({ error: body.error.flatten() }, 400)
      const user = c.get('user')
      const row = db.select().from(users).where(eq(users.id, user.id)).get()!
      if (!verifyPassword(body.data.current, row.passwordHash!)) {
        return c.json({ error: 'current password incorrect' }, 401)
      }
      // Every session started before this moment ends with the old password:
      // whoever knew it may hold a token. The caller gets a fresh session in
      // the answer, so the device that made the change stays signed in.
      const nowSec = Math.floor(Date.now() / 1000)
      db.update(users)
        .set({ passwordHash: hashPassword(body.data.next), sessionsValidFrom: nowSec })
        .where(eq(users.id, user.id))
        .run()
      return c.json({ ok: true, ...(await issueLocalToken(jwtSecret, user.id, nowSec)) })
    })

    // User management covers local accounts only; leftover OIDC rows from a
    // mode switch are inert (no credentials) and invisible here.
    authed.get('/users', adminOnly, (c) => {
      const rows = db.select().from(users).where(isNotNull(users.passwordHash)).all()
      return c.json(rows.map((r) => ({ username: r.username, isAdmin: r.isAdmin ?? false, createdAt: r.createdAt })))
    })

    authed.post('/users', adminOnly, async (c) => {
      const body = createUserSchema.safeParse(await c.req.json().catch(() => null))
      if (!body.success) return c.json({ error: body.error.flatten() }, 400)
      const { username, password, isAdmin } = body.data
      const createdAt = Date.now()
      try {
        db.insert(users)
          .values({ id: randomUUID(), username, passwordHash: hashPassword(password), isAdmin: isAdmin ?? false, createdAt })
          .run()
      } catch {
        return c.json({ error: 'username already exists' }, 409)
      }
      return c.json({ username, isAdmin: isAdmin ?? false, createdAt }, 201)
    })

    authed.delete('/users/:username', adminOnly, (c) => {
      const target = (c.req.param('username') ?? '').toLowerCase()
      if (target === c.get('user').username) {
        return c.json({ error: 'cannot delete your own account' }, 400)
      }
      const result = db.delete(users).where(and(eq(users.username, target), isNotNull(users.passwordHash))).run()
      if (result.changes === 0) return c.json({ error: 'user not found' }, 404)
      return c.json({ ok: true })
    })
  }

  authed.get('/addons', (c) => {
    const user = c.get('user')
    const globalRows = db.select().from(globalAddons).orderBy(globalAddons.position).all()
    const globalUrls = new Set(globalRows.map((r) => r.transportUrl))
    // Global transport URLs can embed the admin's secrets (debrid API keys),
    // so non-admins get them redacted; the opaque id addresses resolution.
    const global = globalRows
      .map(toAddonEntry)
      .map(stripHiddenCatalogs)
      .map(
        (a): AddonEntry =>
          user.isAdmin ? a : { id: a.id, manifest: a.manifest, position: a.position, ...(a.hideCatalogs ? { hideCatalogs: true } : {}) },
      )
    const userList = db
      .select()
      .from(userAddons)
      .where(eq(userAddons.userId, user.id))
      .orderBy(userAddons.position)
      .all()
      .map(toAddonEntry)
      .map((a) => markProvidedGlobally(a, globalUrls))
      .map(stripHiddenCatalogs)
    return c.json({ global, user: userList })
  })

  // Full-collection declaration of the caller's own addons, applied as a diff
  // keyed by transportUrl: kept entries retain their opaque id, manifest and
  // addedAt untouched (no manifest re-fetch — ids must stay stable so clients
  // can hold onto them), new URLs get their manifest fetched server-side
  // (SSRF-guarded, all-or-nothing: one bad manifest fails the request and
  // leaves the old list intact), and URLs absent from the payload are deleted.
  authed.put('/addons', async (c) => {
    const body = addonUrlsSchema.safeParse(await c.req.json().catch(() => null))
    if (!body.success) return c.json({ error: body.error.flatten() }, 400)
    const user = c.get('user')
    const urls = body.data
    const ownUrls = () =>
      new Set(
        db.select({ transportUrl: userAddons.transportUrl }).from(userAddons).where(eq(userAddons.userId, user.id)).all().map((r) => r.transportUrl),
      )
    const saved = await saveAddonList(urls, ownUrls, (fetched, now) =>
      db.transaction((tx) => {
        // A URL read as installed may have been removed by another save while
        // the manifests were fetched: this list keeps it, so the save starts
        // over and fetches it anew rather than dropping it.
        const present = new Set(
          tx.select({ transportUrl: userAddons.transportUrl }).from(userAddons).where(eq(userAddons.userId, user.id)).all().map((r) => r.transportUrl),
        )
        if (urls.some((url) => !fetched.has(url) && !present.has(url))) throw new AddonListChanged()
        // notInArray with an empty list is invalid SQL — clearing the list is a
        // plain per-user delete.
        if (urls.length === 0) tx.delete(userAddons).where(eq(userAddons.userId, user.id)).run()
        else tx.delete(userAddons).where(and(eq(userAddons.userId, user.id), notInArray(userAddons.transportUrl, urls))).run()
        urls.forEach((transportUrl, position) => {
          const manifest = fetched.get(transportUrl)
          if (manifest) {
            // Upsert, not insert: a concurrent save may have installed the same
            // URL between the read above and this transaction — its id wins.
            tx.insert(userAddons)
              .values({ userId: user.id, id: randomUUID(), transportUrl, manifest, position, addedAt: now })
              .onConflictDoUpdate({ target: [userAddons.userId, userAddons.transportUrl], set: { manifest, position } })
              .run()
          } else {
            tx.update(userAddons)
              .set({ position })
              .where(and(eq(userAddons.userId, user.id), eq(userAddons.transportUrl, transportUrl)))
              .run()
          }
        })
        return tx.select().from(userAddons).where(eq(userAddons.userId, user.id)).orderBy(userAddons.position).all()
      }),
    )
    if ('error' in saved) return c.json({ error: saved.error }, saved.status)
    const globalUrls = new Set(
      db.select({ transportUrl: globalAddons.transportUrl }).from(globalAddons).all().map((r) => r.transportUrl),
    )
    return c.json(saved.rows.map(toAddonEntry).map((a) => markProvidedGlobally(a, globalUrls)).map(stripHiddenCatalogs))
  })

  // Per-addon knobs live outside the declarative URL-list PUT so the list
  // contract stays a plain string[]. Currently just catalog visibility.
  authed.patch('/addons/global/:id', adminOnly, async (c) => {
    const body = addonPatchSchema.safeParse(await c.req.json().catch(() => null))
    if (!body.success) return c.json({ error: body.error.flatten() }, 400)
    const result = db.update(globalAddons).set({ hideCatalogs: body.data.hideCatalogs }).where(eq(globalAddons.id, c.req.param('id'))).run()
    if (result.changes === 0) return c.json({ error: 'addon not found' }, 404)
    return c.json({ ok: true })
  })

  authed.patch('/addons/:id', async (c) => {
    const body = addonPatchSchema.safeParse(await c.req.json().catch(() => null))
    if (!body.success) return c.json({ error: body.error.flatten() }, 400)
    const user = c.get('user')
    const result = db
      .update(userAddons)
      .set({ hideCatalogs: body.data.hideCatalogs })
      .where(and(eq(userAddons.userId, user.id), eq(userAddons.id, c.req.param('id'))))
      .run()
    if (result.changes === 0) return c.json({ error: 'addon not found' }, 404)
    return c.json({ ok: true })
  })

  // Same diff contract, admin-only, declares the addons every user sees.
  authed.put('/addons/global', adminOnly, async (c) => {
    const body = addonUrlsSchema.safeParse(await c.req.json().catch(() => null))
    if (!body.success) return c.json({ error: body.error.flatten() }, 400)
    const urls = body.data
    const globalUrls = () => new Set(db.select({ transportUrl: globalAddons.transportUrl }).from(globalAddons).all().map((r) => r.transportUrl))
    const saved = await saveAddonList(urls, globalUrls, (fetched, now) =>
      db.transaction((tx) => {
        const present = new Set(tx.select({ transportUrl: globalAddons.transportUrl }).from(globalAddons).all().map((r) => r.transportUrl))
        if (urls.some((url) => !fetched.has(url) && !present.has(url))) throw new AddonListChanged()
        if (urls.length === 0) tx.delete(globalAddons).run()
        else tx.delete(globalAddons).where(notInArray(globalAddons.transportUrl, urls)).run()
        urls.forEach((transportUrl, position) => {
          const manifest = fetched.get(transportUrl)
          if (manifest) {
            tx.insert(globalAddons)
              .values({ id: randomUUID(), transportUrl, manifest, position, addedAt: now })
              .onConflictDoUpdate({ target: globalAddons.transportUrl, set: { manifest, position } })
              .run()
          } else {
            tx.update(globalAddons).set({ position }).where(eq(globalAddons.transportUrl, transportUrl)).run()
          }
        })
        return tx.select().from(globalAddons).orderBy(globalAddons.position).all()
      }),
    )
    if ('error' in saved) return c.json({ error: saved.error }, saved.status)
    return c.json(saved.rows.map(toAddonEntry).map(stripHiddenCatalogs))
  })

  authed.get('/library', (c) => {
    const user = c.get('user')
    // Tombstones (removedAt set) are included so other devices sync removals.
    const rows = db.select().from(libraryItems).where(eq(libraryItems.userId, user.id)).all()
    return c.json(rows.map(rowToLibraryItem))
  })

  authed.put('/library', async (c) => {
    const body = librarySchema.safeParse(await c.req.json().catch(() => null))
    if (!body.success) return c.json({ error: body.error.flatten() }, 400)
    const user = c.get('user')
    const latest = latestAcceptedTimestamp()
    db.transaction((tx) => {
      for (const item of body.data) {
        tx.insert(libraryItems)
          .values({
            userId: user.id,
            id: item.id,
            type: item.type,
            name: item.name,
            poster: item.poster ?? null,
            addedAt: item.addedAt,
            removedAt: item.removedAt ?? null,
            updatedAt: Math.min(item.updatedAt, latest),
          })
          .onConflictDoUpdate({
            target: [libraryItems.userId, libraryItems.id],
            set: {
              name: sql`excluded.name`,
              poster: sql`excluded.poster`,
              addedAt: sql`excluded.added_at`,
              removedAt: sql`excluded.removed_at`,
              updatedAt: sql`excluded.updated_at`,
            },
            // LWW: strictly-newer wins; ties keep the server row (deterministic).
            setWhere: sql`excluded.updated_at > ${libraryItems.updatedAt}`,
          })
          .run()
      }
    })
    return c.json(db.select().from(libraryItems).where(eq(libraryItems.userId, user.id)).all().map(rowToLibraryItem))
  })

  /** The user's watch history without removal tombstones, which no client is ever sent. */
  const liveWatchStates = (userId: string) =>
    db
      .select()
      .from(watchStates)
      .where(and(eq(watchStates.userId, userId), isNull(watchStates.removedAt)))
      .all()
      .map(rowToWatchState)

  authed.get('/watch-state', (c) => {
    const user = c.get('user')
    return c.json(liveWatchStates(user.id))
  })

  authed.put('/watch-state', async (c) => {
    const body = watchStatesSchema.safeParse(await c.req.json().catch(() => null))
    if (!body.success) return c.json({ error: body.error.flatten() }, 400)
    const user = c.get('user')
    const latest = latestAcceptedTimestamp()
    db.transaction((tx) => {
      for (const state of body.data) {
        tx.insert(watchStates)
          .values({ ...state, updatedAt: Math.min(state.updatedAt, latest), userId: user.id })
          .onConflictDoUpdate({
            target: [watchStates.userId, watchStates.videoId],
            set: {
              itemId: sql`excluded.item_id`,
              positionSec: sql`excluded.position_sec`,
              durationSec: sql`excluded.duration_sec`,
              watched: sql`excluded.watched`,
              name: sql`excluded.name`,
              poster: sql`excluded.poster`,
              // A newer play over a removal clears it, bringing the video back.
              removedAt: sql`excluded.removed_at`,
              updatedAt: sql`excluded.updated_at`,
            },
            setWhere: sql`excluded.updated_at > ${watchStates.updatedAt}`,
          })
          .run()
      }
    })
    return c.json(liveWatchStates(user.id))
  })

  authed.get('/settings', (c) => {
    const user = c.get('user')
    const row = db.select().from(userSettings).where(eq(userSettings.userId, user.id)).get()
    return c.json(row ? { value: row.value, updatedAt: row.updatedAt } : { value: {}, updatedAt: 0 })
  })

  authed.put('/settings', async (c) => {
    const body = settingsSchema.safeParse(await c.req.json().catch(() => null))
    if (!body.success) return c.json({ error: body.error.flatten() }, 400)
    const user = c.get('user')
    db.insert(userSettings)
      .values({
        userId: user.id,
        value: body.data.value,
        updatedAt: Math.min(body.data.updatedAt, latestAcceptedTimestamp()),
      })
      .onConflictDoUpdate({
        target: userSettings.userId,
        set: { value: sql`excluded.value`, updatedAt: sql`excluded.updated_at` },
        setWhere: sql`excluded.updated_at > ${userSettings.updatedAt}`,
      })
      .run()
    const row = db.select().from(userSettings).where(eq(userSettings.userId, user.id)).get()!
    return c.json({ value: row.value, updatedAt: row.updatedAt })
  })

  authed.get('/addon-proxy', async (c) => {
    const target = c.req.query('url')
    if (!target) return c.json({ error: 'url query param required' }, 400)
    const retryAfter = proxiedFileLimiter.take(c.get('user').id)
    if (retryAfter !== null) {
      c.header('Retry-After', String(retryAfter))
      return c.json({ error: 'rate_limited', retryAfter }, 429)
    }
    try {
      return await doSafeFetch(target, { signal: AbortSignal.timeout(PROXIED_FILE_TIMEOUT_MS) })
    } catch (err) {
      if (err instanceof ProxyTargetError) return c.json({ error: err.message }, 400)
      return c.json({ error: 'upstream fetch failed' }, 502)
    }
  })

  const installedAddons = (userId: string) => ({
    global: db.select().from(globalAddons).orderBy(globalAddons.position).all(),
    own: db.select().from(userAddons).where(eq(userAddons.userId, userId)).orderBy(userAddons.position).all(),
  })

  // Effective addon set for a user: globals (by position) then their own (by
  // position). This ordering is the resolution priority for meta/streams/subs.
  // A personal copy of a global addon is left out: it would ask the same
  // addon twice for every lookup. It stays installed, and comes back into use
  // if the global entry is removed.
  const effectiveAddons = (userId: string): EffectiveAddon[] => {
    const { global, own } = installedAddons(userId)
    const globalUrls = new Set(global.map((a) => a.transportUrl))
    return [...global, ...own.filter((a) => !globalUrls.has(a.transportUrl))].map(toAddonEntry)
  }

  // An app that asks the user's own addons itself, from the user's device,
  // sends `ownAddons=device`: the server then asks only the global addons, so
  // a personal addon is never fetched from the server's address. Apps that do
  // not send it get every addon, as before. Undefined for any other value.
  const resolvingAddons = (userId: string, ownAddons: string | undefined): EffectiveAddon[] | undefined => {
    if (ownAddons === undefined) return effectiveAddons(userId)
    if (ownAddons !== 'device') return undefined
    return installedAddons(userId).global.map(toAddonEntry)
  }
  const OWN_ADDONS_PROBLEM = 'ownAddons must be device'

  authed.get('/catalog', async (c) => {
    const addon = c.req.query('addon')
    const type = c.req.query('type')
    const id = c.req.query('id')
    if (!addon || !type || !id) return c.json({ error: 'addon, type and id are required' }, 400)
    const extra: Record<string, string> = {}
    for (const [key, value] of Object.entries(c.req.query())) {
      if (key === 'addon' || key === 'type' || key === 'id') continue
      extra[key] = value
    }
    const extraProblem = catalogExtraProblem(extra)
    if (extraProblem) return c.json({ error: extraProblem }, 400)
    // `addon` is the opaque entry id — the transport URL never round-trips
    // through clients (global URLs can embed secrets). Looked up across every
    // installed addon, personal copies of globals included: their catalogs
    // are no longer listed, but a client still holding an older list gets its
    // row answered by the same addon rather than refused.
    const { global, own } = installedAddons(c.get('user').id)
    const entry = [...global, ...own].map(toAddonEntry).find((a) => a.id === addon)
    if (!entry) return c.json({ error: 'addon not installed' }, 403)
    try {
      return c.json(await fetchCatalog(entry, type, id, extra, resolveContext))
    } catch {
      return c.json({ error: 'catalog fetch failed' }, 502)
    }
  })

  authed.get('/meta', async (c) => {
    const type = c.req.query('type')
    const id = c.req.query('id')
    if (!type || !id) return c.json({ error: 'type and id are required' }, 400)
    const addons = resolvingAddons(c.get('user').id, c.req.query('ownAddons'))
    if (!addons) return c.json({ error: OWN_ADDONS_PROBLEM }, 400)
    const res = await resolveMetaWithCast(addons, type, id, resolveContext)
    if (!res) return c.json({ error: 'no metadata found' }, 404)
    return c.json(res)
  })

  // Binge continuation (see `resolveNextEpisode`): the next episode, plus the
  // same addon's stream for it with the same bingeGroup when there is one.
  authed.get('/next-episode', async (c) => {
    const type = c.req.query('type')
    const metaId = c.req.query('metaId')
    const videoId = c.req.query('videoId')
    if (!type || !metaId || !videoId) return c.json({ error: 'type, metaId and videoId are required' }, 400)
    const addonId = c.req.query('addon')
    const bingeGroup = c.req.query('bingeGroup')
    if (bingeGroup !== undefined && bingeGroup.length > MAX_BINGE_GROUP_LENGTH) return c.json({ error: 'bingeGroup too long' }, 400)
    const addons = resolvingAddons(c.get('user').id, c.req.query('ownAddons'))
    if (!addons) return c.json({ error: OWN_ADDONS_PROBLEM }, 400)

    const result = await resolveNextEpisode(
      addons,
      { type, metaId, videoId, addonId, bingeGroup },
      resolveContext,
    )
    if (!result) return c.json({ error: 'no metadata found' }, 404)
    return c.json(result)
  })

  // Streams come back as the addons grouped them, each annotated with its
  // rank for the device the optional query describes (see rankStreamResults).
  authed.get('/streams', async (c) => {
    const type = c.req.query('type')
    const videoId = c.req.query('videoId')
    if (!type || !videoId) return c.json({ error: 'type and videoId are required' }, 400)
    const ranking = streamRankingQuerySchema.safeParse({
      lineMbps: c.req.query('lineMbps'),
      screenHeight: c.req.query('screenHeight'),
      runtimeSeconds: c.req.query('runtimeSeconds'),
    })
    if (!ranking.success) return c.json({ error: 'invalid ranking parameters' }, 400)
    const addons = resolvingAddons(c.get('user').id, c.req.query('ownAddons'))
    if (!addons) return c.json({ error: OWN_ADDONS_PROBLEM }, 400)
    const result = await resolveStreams(addons, type, videoId, resolveContext)
    const { lineMbps, runtimeSeconds } = ranking.data
    return c.json(rankStreamResults(result, { lineMbps, runtimeSeconds }))
  })

  authed.get('/subtitles', async (c) => {
    const type = c.req.query('type')
    const videoId = c.req.query('videoId')
    if (!type || !videoId) return c.json({ error: 'type and videoId are required' }, 400)
    const rawSize = c.req.query('videoSize')
    const query = {
      videoHash: c.req.query('videoHash'),
      videoSize: rawSize === undefined ? undefined : Number(rawSize),
      filename: c.req.query('filename'),
    }
    const problem = subtitleQueryProblem(query)
    if (problem) return c.json({ error: problem }, 400)
    const addons = resolvingAddons(c.get('user').id, c.req.query('ownAddons'))
    if (!addons) return c.json({ error: OWN_ADDONS_PROBLEM }, 400)
    return c.json(await resolveSubtitles(addons, type, videoId, query, resolveContext))
  })

  // What this server offers beyond the shared contract, so the apps can hide
  // what it lacks. Magnets need a debrid account this server never holds.
  // `ownAddonsOnDevice`: resolution honours `ownAddons=device`.
  authed.get('/capabilities', (c) =>
    c.json({
      people: tmdb !== null,
      lookup: tmdb !== null,
      magnets: { enabled: false, cachedOnly: true },
      ownAddonsOnDevice: true,
    }),
  )

  /** Answers a people or lookup route: 404 without a token, 429 past the account's budget, else the shared answer. */
  const peopleRoute = async (
    c: Context<{ Variables: AuthVariables }>,
    answer: (client: NonNullable<typeof tmdb>) => Promise<RouteAnswer>,
  ): Promise<Response> => {
    if (!tmdb) return c.json({ error: 'not_available' }, 404)
    const retryAfter = peopleLimiter.take(c.get('user').id)
    if (retryAfter !== null) {
      c.header('Retry-After', String(retryAfter))
      return c.json({ error: 'rate_limited', retryAfter }, 429)
    }
    const result = await answer(tmdb)
    return c.json(result.body as object, result.status)
  }

  authed.get('/people/search', (c) => peopleRoute(c, (client) => peopleSearchAnswer(client, c.req.query('q'), logUpstream)))
  authed.get('/people/:tmdbId', (c) => peopleRoute(c, (client) => personAnswer(client, c.req.param('tmdbId'), logUpstream)))
  // A pasted IMDb or TVDB link, as the title (by IMDb id) or person it names.
  authed.get('/lookup', (c) =>
    peopleRoute(c, (client) => lookupAnswer(client, c.req.query('source'), c.req.query('id'), logUpstream)),
  )

  app.route('/', authed)
  return app
}

function rowToLibraryItem(r: typeof libraryItems.$inferSelect): LibraryItem {
  return {
    id: r.id,
    type: r.type,
    name: r.name,
    poster: r.poster ?? undefined,
    addedAt: r.addedAt,
    removedAt: r.removedAt ?? undefined,
    updatedAt: r.updatedAt,
  }
}

function rowToWatchState(r: typeof watchStates.$inferSelect): WatchState {
  return {
    videoId: r.videoId,
    itemId: r.itemId,
    positionSec: r.positionSec,
    durationSec: r.durationSec,
    watched: r.watched,
    name: r.name ?? undefined,
    poster: r.poster ?? undefined,
    updatedAt: r.updatedAt,
  }
}

/**
 * Server-side view of an addon entry: unlike the wire `AddonEntry` (where the
 * transport URL is redacted on global entries for non-admins), resolution
 * always needs the URL.
 */
type EffectiveAddon = AddonEntry & { transportUrl: string }

/**
 * Wire-only redaction for hidden catalogs: the stored manifest keeps them, but
 * clients never see them — Home/search lose the rows with zero client logic.
 * The flag still ships because Settings must distinguish "catalogs hidden"
 * from "addon has no catalogs" to offer the un-hide toggle.
 */
function stripHiddenCatalogs<T extends AddonEntry>(a: T): T {
  return a.hideCatalogs ? { ...a, manifest: { ...a.manifest, catalogs: [] } } : a
}

/**
 * Flags a personal entry whose transport URL the admin also installs for
 * everyone. The URL, not the manifest id, decides: one addon installed with
 * different configuration shares an id but answers differently.
 */
function markProvidedGlobally(a: EffectiveAddon, globalUrls: ReadonlySet<string>): EffectiveAddon {
  return globalUrls.has(a.transportUrl) ? { ...a, providedGlobally: true } : a
}

function toAddonEntry(r: {
  id: string
  transportUrl: string
  manifest: Manifest
  position: number
  hideCatalogs: boolean
}): EffectiveAddon {
  return {
    id: r.id,
    transportUrl: r.transportUrl,
    manifest: r.manifest,
    position: r.position,
    ...(r.hideCatalogs ? { hideCatalogs: true } : {}),
  }
}
