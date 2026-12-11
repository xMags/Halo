# Halo — agent guide

Open media center: Stremio addon protocol, iOS-first, device-local downloads
for offline watching (the feature Stremio lacks). Single user, self-hosted API
(eventually halo.ditto.moe). Server never stores media and the apps never run
a torrent client: streams come from debrid/HTTP addons as direct URLs, and a
magnet pasted into Search plays only through a server's debrid account when
its `/capabilities` offers magnets (this API reports them off).

## Layout & commands

pnpm workspace monorepo, Node 22, TS strict everywhere. `packages/core` ships
raw TS source (`main: src/index.ts`) — tsx and vitest consume it directly, there is
no build orchestration on purpose.

| Path | What | Verify with |
| --- | --- | --- |
| `packages/core` | Addon protocol client, addon resolvers shared by the API and the on-device backend, subtitle utils (OpenSubtitles hash, srt→vtt, languages), typed API client and `DeviceBackend`; Search's rules (`search/`: the reveal-once board and pasted-input classifier), people and TMDB (`people/`) and magnet readers and card policy (`magnets/`) | `pnpm --filter @halo/core typecheck` + `pnpm --filter @halo/core test` |
| `apps/api` | Hono + Drizzle/better-sqlite3 sync backend | `pnpm --filter @halo/api test` (vitest), then curl |
| `apps/mobile` | Compose Multiplatform client (iOS-first, Android kept compiling) over libmpv, plus an Android TV / Fire TV app in the same APK (`androidMain/.../tv/`). Standalone Gradle project outside the pnpm workspace; its `README.md` is the guide | `.\gradlew.bat :composeApp:compileCommonMainKotlinMetadata` and `:composeApp:compileTestKotlinIosSimulatorArm64` (Apple framework and XCUITests need macOS) |
| `apps/desktop-qt` | The desktop client: Qt 6 / QML / C++ over libmpv (Windows x64 first, Linux best effort), signed in or without an account, device-local downloads. CMake project outside the pnpm workspace, one library per folder (`core/`, `player/`, `platform/`, `app/`, `ui/`); its `README.md` is the guide. Not released yet: Windows 1.1.0 was the retired Tauri app, whose code left the repository on 2026-12-06 and gets no fixes | `scripts\check.ps1` (build with warnings as errors, Qt Test suites, `qmllint`; needs `vendor/mpv/libmpv-2.dll`, see `vendor/README.md`) |

Dev: `pnpm dev` (api :8787, needs `apps/api/.env` from `.env.example`).
Search's rules are written three times, in `@halo/core` (the API), in Kotlin
(`apps/mobile`, `browse/`, `people/`, `magnets/`) and in C++
(`apps/desktop-qt/core/`), and all are held to the same JSON cases in
`packages/core/test/vectors/`: the core and Qt tests read them directly, and
mobile's `generateRuleVectors` Gradle task compiles them into its common
tests. Change a rule in all three, with a case in the vectors.

People search, person pages and IMDb/TVDB lookups need TMDB: the API reads
`TMDB_READ_TOKEN` (`apps/api/.env.example`; unset turns them off), and Halo
without an account uses the viewer's own key, kept in the device's secure
storage and never synced.

Halo without an account answers on the device with the server's own rules,
also written three times: `DeviceBackend` and the addon resolvers in
`@halo/core`, the Kotlin port in `apps/mobile` (`device/`), and the C++ port in
`apps/desktop-qt` (`core/addons/`, `core/device/`, TMDB in `core/people/`).
Change resolution, record validation or merging in all three.

Client work against a disposable server: `pnpm --filter @halo/api dev:fixtures`
runs the real API on :18790 in local mode (`admin`/`fixture-pass`) over an
in-memory DB and canned addons, seeded with addons, a library and watch history
(`--passthrough` swaps in real addons over the network; `--media <file>` serves
one video with byte ranges beside the API and points every canned stream at it,
which is what makes the picker→player path exercisable). Addons are injected
through `createApp`'s `safeFetch` because the SSRF guard rejects loopback with
no override — so a fake addon cannot simply be hosted on the dev machine. The
same canned addons are also served over plain HTTP at
`/dev/addons/{catalogs,streams,subs,cloud}/manifest.json`, for Halo without an
account, which asks addons directly and has no such guard.

The desktop app has no server screen: its server is built in from
`HALO_SERVER_URL` (git-ignored `apps/desktop-qt/.env.local`, from
`.env.example`, read when CMake configures), and it refuses to start without a
usable one. Point a run at the fixture server by setting that variable in the
environment, which beats the built-in one. Check runs (`--smoke`,
`--snapshot`, `--open`, ...) keep their settings and session under
`HaloPreview-check`, apart from the person's own, and open off-screen.

## Architecture invariants

- **Desktop is a thin client over mpv, Stremio-style.** Signed in, the Qt app
  (`apps/desktop-qt`) goes through `AccountBackend` over `HaloClient`
  (`core/api/`): the server resolves the add-ons for everyone, and the
  account's own add-ons are asked from the PC (`ownAddons=device`, offered
  by a server whose `/capabilities` names `ownAddonsOnDevice`), so the server
  keeps the list but never fetches a personal add-on to play. The phone and
  TV apps do the same through their own `AccountBackend` (`apps/mobile`,
  `device/`). Without an account, `DeviceBackend`
  (`core/device/`) answers the same `Backend` interface on the PC, and pages
  never tell the two apart. Signing in moves the PC's data and downloads into
  the account (`AccountMove`, `DownloadEngine::adoptAccount`). Each folder is one
  library with its own include root, so a lower layer cannot reach a higher
  one; types reach QML only through `app/qml/ForeignTypes.h`. The video is an
  item in the Qt Quick scene (`player/render/VideoSurface`): mpv draws through
  its render API into a texture on the window's own device (Direct3D 11 on
  Windows, OpenGL elsewhere), so the UI is drawn over it in the same window.
  HDR (Windows) is an HDR10 swapchain plus `ui/shaders/hdr_compositor.frag`,
  which blends the UI and the PQ video in linear light; its README holds the
  measured levels. The process refuses other programs' hook DLLs
  (`platform/process/`) so overlays such as RivaTuner's cannot load where mpv
  renders; that only works as the first thing `main()` does, before any
  window exists. Unhandled exceptions go to `crash.log` (`core/diagnostics/`).
- **Sync is last-write-wins by `updatedAt` everywhere** (watch-state, library,
  settings). Clients send their timestamp; server upserts only strictly-newer
  (`setWhere: excluded.updated_at > …`). Library removals are tombstones
  (`removedAt`), never hard deletes — they must survive stale re-adds.
- **Auth is one of two deployment-exclusive modes (`AUTH_MODE=oidc|local`),
  never both at once.** Clients discover the mode via public `GET /auth/config`
  and branch there; only a definitive rejection (OIDC `invalid_grant` / local
  refresh 401) signs the device out — network failures must not. Every sync
  table is keyed by user id (FK, `ON DELETE CASCADE`). Addons split into
  admin-managed `global_addons` and per-user `user_addons`.
  - **oidc** (the ditto deployment): the API is a pure resource server. It
    verifies RS256 access tokens against `OIDC_ISSUER`'s JWKS (`jose`, `iss` +
    `aud` pinned so tokens minted for other ditto apps are rejected) and never
    mints tokens of its own. Users are JIT-provisioned on first verified
    request with `users.id` = IdP `sub`; admin = the `OIDC_ADMIN_GROUP` UUID
    appearing in the token's `groups` claim (a custom Authentik scope mapping
    emits group UUIDs — names would break on rename), computed per request,
    never stored. The native mobile app signs in with PKCE in the system
    browser (`ASWebAuthenticationSession` on iOS, a Custom Tab on Android) and
    keeps rotating refresh tokens in platform secure storage (Keychain; an
    Android Keystore-backed store) behind a single-flight refresh.
  - **local** (self-host without an IdP): the API mints its own 30-day HS256
    session JWTs (scrypt password hashes, timing-decoy + rate-limited login,
    `ADMIN_PASSWORD` seeds the first admin, admin-managed user CRUD). Stored
    `is_admin`; `password_hash` is NULL on OIDC rows and usernames are unique
    only among local rows (partial index) — an IdP rename must never collide.
    `POST /auth/refresh` slides the session (a valid token buys a fresh one, up
    to a 90-day `auth_time` cap); revocation = deleting the user, which kills
    tokens on the next request's row lookup. A TV signs in with a code
    approved on a phone (`/auth/config` says `deviceSignIn: true`):
    `POST /auth/device/start` and `POST /auth/device/token` (RFC 8628's
    answers), approved on the server's own script-free page `GET /auth/device`
    with username and password (`POST /auth/device/approve`, sharing the
    login limiter and timing decoy). Pending codes live in memory only,
    hashed, capped, and released once (`src/deviceSignIn.ts`).
  - **Other modes** are for sign-in add-ons, not this server. An app can
    bundle one for a further `/auth/config` mode from the git-ignored `local/`
    folder at the repo root: desktop compiles `local/desktop-qt/addons.cmake`
    into `halo_core` (`core/auth/SignInAddon.h`), mobile builds `local/mobile` in place of
    `src/signInAddons` and takes its Android callback path from there
    (`build.gradle.kts`). Public builds carry none and report such a server
    as unsupported. An add-on runs its browser sign-in and hands back a bearer
    token; the app keeps that session, and its post-401 hook asks the
    server's `/auth/me` (accepted keeps it, 401 signs out, anything else
    keeps it).
- **Server-side addon fetches are SSRF-guarded, not origin-allowlisted**: the
  `/addon-proxy`, manifest resolution, and the catalog/meta/stream/subtitle
  endpoints all fetch arbitrary public CDNs, so the guard is auth + URL/protocol
  pre-check + private/reserved-IP rejection + per-hop redirect re-validation,
  with a connect-time DNS lookup hook (`safeFetch.ts`) that re-checks the
  resolved address to close the rebinding TOCTOU (`proxyGuard.ts` holds the
  blocklist). Don't "simplify" it to an allowlist; don't remove the redirect
  loop or the lookup hook. Addon hosts that block the server's own address
  (AcmeStreams refuses cloud IPs) can take an egress route instead
  (`ADDON_EGRESS_PROXY` + `ADDON_EGRESS_HOSTS`): a CONNECT-only proxy
  (`egressProxy.ts`, run as `egressMain.ts` from the same image) on a machine
  they accept, reached over Tailscale. The route is chosen per hop, listed
  hosts go over https:443 only (the proxy must never see a URL, since addon
  URLs carry API keys), and the proxy itself admits only its listed peers,
  hosts and port and re-checks the blocklist on the address it dials.
- **SQLite schema is evolved via drizzle-kit migrations run at boot**
  (`db.ts` `migrate()` over `apps/api/drizzle`, foreign keys enabled). Add a new
  migration for schema changes; the `:memory:` test DBs run them too.
- **Subtitle quality = hash matching.** The OpenSubtitles hash (size + first/
  last 64 KiB) is computed via HTTP range requests for streams and from disk
  for downloads, then passed as `videoHash`/`videoSize` extras. This is the
  root fix for "inaccurate subs" — never regress to bare id search.
- **Downloads are device-local, on mobile and desktop.** One entry per
  videoId, grouped by `itemId` in UI, chosen subtitle downloaded alongside.
  - **mobile** (`apps/mobile`): platform-owned background transfers, a
    WorkManager foreground worker on Android and a background `URLSession` on
    iOS, so ordinary process death reconciles with the OS-owned work. Source
    URLs and headers live only in encrypted request records (Keychain items on
    iOS), never in the download index; its `README.md` has the details.
  - **desktop**: a C++ engine (`core/downloads/`) owns the queue, the index
    and the files, on a thread of its own behind `DownloadService`; the UI
    reads a copy and queues commands. The index never holds a source URL or
    header: those are sealed in a per-job request vault (DPAPI on Windows,
    the Secret Service on Linux). Interrupted transfers resume by `Range`
    only when the source allows it. The engine's tests are the retired Tauri
    engine's, ported one for one (`core/downloads/TESTS.md`), and the on-disk
    index keeps that engine's format.

## Workspace gotchas

- **pnpm blocks native postinstalls** unless listed in `pnpm-workspace.yaml`
  `onlyBuiltDependencies` (better-sqlite3, esbuild).
- **pnpm runs `nodeLinker: hoisted`** (`pnpm-workspace.yaml`): the API image
  starts with `node --import tsx` from the repo root, which resolves only
  because hoisting puts tsx in the root `node_modules`. Under the default
  isolated layout the container exits with `ERR_MODULE_NOT_FOUND`. Don't remove
  it without changing that start command and re-running the image.

## Releases

Every release also updates the product site, https://halo.lastprojects.com, which
lives in the private repository `xMags/Product-Sites` (folder `halo/`). Its download
buttons link this repository's release files by name, and the names carry the version
(`Halo_X.Y.Z_x64-setup.exe`, `Halo_X.Y.Z_arm64-setup.exe`, `Halo_X.Y.Z_android-arm64.apk`),
so once the GitHub release is published, update the links and the "Download Halo X.Y.Z"
heading there. The steps are under "After a product release" in that repository's
README. Pushing it deploys, so ask first.

## Conventions

- Conventional commits, atomic, self-contained messages (no external doc refs).
- Never push without explicit permission. Linear history, no merge commits.
- Explicit imports only; early returns; zod-validate every API request body —
  client input is untrusted even from our own app.
- Mobile UI matches the `HaloColors` tokens in `apps/mobile`'s
  `ui/HaloTheme.kt`. Desktop colours are the tokens in `apps/desktop-qt`'s
  `app/theme/Palette.*` (both schemes; QML reads them as
  `HaloTheme.palette`), and control sizes are held by `tst_ui_metrics`.
  Responsive metrics follow the content column's width (`Breakpoints` in
  `ui/components/`), never the window's: the design measures the content
  column.
