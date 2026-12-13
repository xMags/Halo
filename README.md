<div align="center">
  <img
    src=".github/halo-logo.png"
    alt="Halo logo"
    width="150"
    height="150"
  >

  <h1>Halo</h1>

  <p>
    <strong>A self-hosted media center for discovering, streaming, and downloading movies and series across your devices.</strong>
  </p>

  <p>
    Bring your own Stremio-compatible addons. Halo keeps your library, watch progress, addons, and preferences in sync while media travels directly from your chosen provider to the device.
  </p>

  <p>
    <a href="https://github.com/xMags/Halo/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/xMags/Halo?style=for-the-badge&labelColor=20232a&color=0A84FF&label=release"></a>
    <img alt="Platforms" src="https://img.shields.io/badge/platforms-Android%20%7C%20Android%20TV%20%7C%20iOS%20%7C%20Windows-0A84FF?style=for-the-badge&labelColor=20232a">
    <img alt="Addon protocol" src="https://img.shields.io/badge/addons-Stremio%20protocol-8B5CF6?style=for-the-badge&labelColor=20232a">
    <img alt="Playback" src="https://img.shields.io/badge/playback-libmpv-16A34A?style=for-the-badge&labelColor=20232a">
    <img alt="Backend" src="https://img.shields.io/badge/backend-self--hosted-F97316?style=for-the-badge&labelColor=20232a">
    <img alt="Status" src="https://img.shields.io/badge/status-active%20development-EAB308?style=for-the-badge&labelColor=20232a">
  </p>

  <p>
    <a href="https://halo.lastprojects.com">Website</a> ·
    <a href="https://lastprojects.com/docs/halo">Guides</a> ·
    <a href="#download">Download</a> ·
    <a href="#why-halo">Why Halo</a> ·
    <a href="#features">Features</a> ·
    <a href="#project-status">Project Status</a> ·
    <a href="#architecture">Architecture</a> ·
    <a href="#quick-start">Quick Start</a> ·
    <a href="#client-development">Client Development</a>
  </p>
</div>

<p align="center">
  <img src=".github/screenshots/desktop-home-qt.png" alt="The new Halo desktop app on Windows: the Home page with a featured title, Continue watching and Recently watched" width="900">
</p>

<p align="center"><sub>The new Halo desktop app on Windows, in development, shown with the fixture server's sample data.</sub></p>

## Download

Halo 1.1.0 is available for Windows (x64 and ARM) and Android.

| Platform | Download | Requirements |
| --- | --- | --- |
| Windows | [Halo_1.1.0_x64-setup.exe](https://github.com/xMags/Halo/releases/download/v1.1.0/Halo_1.1.0_x64-setup.exe) | Windows 10 or 11, 64-bit Intel or AMD |
| Windows on ARM | [Halo_1.1.0_arm64-setup.exe](https://github.com/xMags/Halo/releases/download/v1.1.0/Halo_1.1.0_arm64-setup.exe) | Windows 11 on ARM, for example Snapdragon laptops |
| Android | [Halo_1.1.0_android-arm64.apk](https://github.com/xMags/Halo/releases/download/v1.1.0/Halo_1.1.0_android-arm64.apk) | Android 8.0 or newer, arm64 |

Release notes, checksums and every earlier version are on the [releases page](https://github.com/xMags/Halo/releases); the newest one is always at [releases/latest](https://github.com/xMags/Halo/releases/latest).

- **Windows:** the installer is not code-signed, so SmartScreen may warn before it runs. Choose "More info", then "Run anyway". It installs for all users, so Windows asks for permission. Video plays through mpv's official `libmpv` build ([source](https://github.com/shinchiro/mpv-winbuild-cmake)), GPL like Halo itself.
- **Windows 1.1.0 is the last of the old desktop app.** It stays available, but it gets no more updates or fixes, and its code has left this repository. The next Windows release is the new Qt desktop app shown above.
- **Android:** open the APK and allow installs from your browser or file manager when asked. It is signed with Halo's own key, not distributed through a store.
- **iOS:** there is no packaged build yet; see [Client Development](#client-development) to build it yourself.

The released apps sign in to the Halo server hosted for MagnetoFX accounts, and also work without an account, keeping your addons, library and history on the device. To use them with a server of your own, build from source as described under [Client Development](#client-development).

> [!IMPORTANT]
> Halo is under active development. The API between the apps and the server is not yet promised to stay stable across versions.

## Credits

<p align="center">
  <a href="https://github.com/cryguy">
    <img src="https://github.com/cryguy.png" width="96" height="96" alt="cryguy's avatar">
  </a>
</p>

Halo was originally created by **[cryguy](https://github.com/cryguy)**, who built the foundations it still runs on.

He's too busy these days, so [xMags](https://github.com/xMags) is continuing to build Halo out of respect for an overworked, underpaid friend. Same foundations, more native apps, and a solemn promise never to touch his SSRF guard.

> [!IMPORTANT]
> **If you're cryguy's boss:** please pay him more. :D

## Why Halo

Most media-center clients either depend on someone else's hosted service or make every device keep its own disconnected state. Halo separates those concerns:

- A small self-hosted API owns accounts, addon configuration, library entries, watch progress, and playback preferences.
- Stremio-compatible addons provide catalogs, metadata, streams, and subtitles.
- Device clients play or download the selected provider URL directly. The Halo server does not store media files.

That gives you one private source of truth without turning the server into a bandwidth-heavy media relay.

## Features

- Use existing [Stremio-compatible](https://github.com/Stremio/stremio-addon-sdk/blob/master/docs/protocol.md) catalog, metadata, stream, and subtitle addons.
- Browse movies and series, search across installed catalogs, and choose a source explicitly.
- Find actors, directors and writers, open their pages, and paste a title's link straight into Search. Without an account this uses your own free TMDB key, kept on the device.
- Synchronize library items, watch progress, addon order, and playback preferences per user.
- Authenticate with Halo-managed local accounts or an external OpenID Connect provider.
- Play through libmpv with audio-track selection, embedded and external subtitles, subtitle styling, resume, and next-episode support.
- Download media to Windows, Android or iOS for offline playback, with durable background transfers that resume after a restart.
- On Windows, each title gets its own folder in your downloads, with its logo and art saved beside the video so finished downloads look right offline.
- Adapt the native mobile interface across phones, tablets, portrait, and landscape layouts.
- Watch on Android TV and Fire TV with the remote alone, signing in by scanning a QR code with your phone (in progress).
- Keep administrator-managed provider transport URLs out of non-admin responses through opaque addon identifiers.

> [!NOTE]
> Halo does not provide media, debrid access, or addon credentials. Availability and performance depend on the addons and providers you configure.

## Project Status

| Component | Current status | Implementation |
| --- | --- | --- |
| `apps/mobile` | Mobile client for Android and iOS: browsing, playback, sync, settings, and durable downloads (phones and tablets) are implemented. | Kotlin Multiplatform, Compose Multiplatform, Ktor, libmpv |
| Android TV | A TV app for Android TV and Fire TV, in the same Android APK as the mobile client. In progress. | Kotlin, Compose Multiplatform, libmpv |
| `apps/desktop-qt` | The desktop client, in development: browsing, search, people, playback with HDR, sync, settings, offline downloads, and an installer are implemented. Not released yet; it works with or without an account and builds for Windows x64, with Linux as best effort. | Qt 6, QML, C++, libmpv |
| `apps/api` | Self-hosted API with local and OIDC authentication, SQLite persistence, addon resolution, and per-user synchronization. | Node.js 22, Hono, Drizzle ORM, SQLite |
| `packages/core` | Shared Stremio protocol types, addon client, subtitle tools, and TypeScript API client. | TypeScript |

Platform floors in the current native configuration are Android 8.0 (API 26) and iOS 15.1. The desktop app targets Windows first and also builds on Linux.

## Architecture

```mermaid
flowchart LR
    addons["Stremio-compatible addons<br/>catalogs, metadata, streams, subtitles"]
    api["Halo API<br/>authentication + addon resolution + sync"]
    db[("SQLite<br/>users + library + watch state + settings")]
    mobile["Native mobile client<br/>Android + iOS"]
    desktop["Desktop client<br/>Windows"]
    provider["Media provider<br/>direct stream or download"]

    mobile <--> api
    desktop <--> api
    api <--> db
    api <--> addons
    mobile -->|play or download| provider
    desktop -->|play| provider
```

The API resolves installed addons and returns normalized results to authenticated clients. Once a stream is selected, playback and downloads use the provider URL directly. Only account and synchronization data are persisted by Halo.

### Repository layout

```text
apps/api/             Hono API, authentication, SQLite schema, and addon fan-out
apps/desktop-qt/      Qt and C++ desktop client with a native mpv player
apps/mobile/          Compose Multiplatform client for Android, iOS and Android TV
packages/core/        Shared TypeScript addon and API contracts
```

## Quick Start

The fastest local path is the Node.js API in local-account mode.

### Requirements

- Node.js 22 or newer
- Corepack, included with Node.js
- Git

### 1. Install dependencies

```powershell
corepack enable
corepack pnpm install --frozen-lockfile
```

### 2. Configure the API

Copy the documented environment template:

```powershell
Copy-Item apps/api/.env.example apps/api/.env
```

For a simple private deployment, edit `apps/api/.env` and select local authentication:

```dotenv
AUTH_MODE=local
ADMIN_PASSWORD=<choose-a-strong-password>
JWT_SECRET=<generate-a-random-secret-of-at-least-32-characters>
DATA_DIR=./data
PORT=8787
```

Do not commit this file. On first boot, Halo creates the local `admin` account from `ADMIN_PASSWORD`. After that, the password can be changed through a client and additional users can be managed by an administrator.

For an existing identity provider, keep `AUTH_MODE=oidc` and configure the issuer, client ID, and administrator group described in [`apps/api/.env.example`](apps/api/.env.example).

### 3. Start the API

```powershell
corepack pnpm --filter @halo/api dev
```

Verify it from another terminal:

```powershell
Invoke-RestMethod http://localhost:8787/health
```

The response should contain `ok: true`.

### Docker

`apps/api/Dockerfile` builds the API image. Build it from the repository root, which is the build context, and start a standalone container with a persistent SQLite volume:

```powershell
docker build -f apps/api/Dockerfile -t halo-api .
docker run --name halo-api --init --restart unless-stopped `
  --env-file apps/api/.env -e DATA_DIR=/data -p 8787:8787 `
  --read-only --tmpfs /tmp:size=64m --cap-drop ALL `
  --security-opt no-new-privileges:true -v halo_data:/data halo-api
```


## Client Development

The desktop app has its server built in when it is compiled, from `HALO_SERVER_URL` in the git-ignored `apps/desktop-qt/.env.local` (copy [`apps/desktop-qt/.env.example`](apps/desktop-qt/.env.example)); an environment variable of the same name overrides it at run time. The native mobile client asks for the Halo server URL on first use. Use `http://localhost:8787` on the development machine, `http://10.0.2.2:8787` from the standard Android emulator, or the development machine's LAN address from a physical device.

### Android

Requirements:

- Android Studio with Android SDK 36
- JDK 17 or the bundled Android Studio runtime

Build a debug APK on Windows:

```powershell
Set-Location apps/mobile
.\gradlew.bat :composeApp:assembleDebug
```

The APK is written to `apps/mobile/composeApp/build/outputs/apk/debug/composeApp-debug.apk`.

Release builds intentionally fail unless signing credentials are supplied through local Gradle properties or environment variables. Never commit signing credentials.

### iOS

iOS requires macOS, Xcode, XcodeGen, and the MPVKit layout documented by the native project. The main development flow is:

```bash
cd apps/mobile
./gradlew :composeApp:linkDebugFrameworkIosSimulatorArm64
cd iosApp
xcodegen generate
open Halo.xcodeproj
```

See [`apps/mobile/README.md`](apps/mobile/README.md) for the native architecture, fixture servers, and test-suite requirements.

### Desktop

The desktop app is Qt Quick over a native mpv player: no webview, no Electron, and media decoding never happens in a browser engine.

Requirements:

- Qt 6.8 or newer (built against 6.10.3), CMake 3.25 or newer, Ninja and Git
- Visual Studio with the C++ tools on Windows, or GCC and the Qt, libsecret and libmpv packages listed in the Qt client's README on Linux
- mpv's official `libmpv-2.dll` build on Windows, placed as described in [`apps/desktop-qt/vendor/README.md`](apps/desktop-qt/vendor/README.md)

Build, test and run on Windows:

```powershell
Set-Location apps/desktop-qt
scripts\build-qt.ps1    # once: builds Qt 6.10.3 with Halo's text patches
scripts\check.ps1
.\build\windows-msvc-release\halo-preview.exe
```

On Windows the app builds against that patched, static Qt, linked into the executable (see [`apps/desktop-qt/third_party/qt/README.md`](apps/desktop-qt/third_party/qt/README.md)); `HALO_QT_DIR` names another kit. On Linux, run `scripts/check.sh`. `scripts/package.ps1` builds the Windows installer. See [`apps/desktop-qt/README.md`](apps/desktop-qt/README.md) for the layout, HDR, the self-tests and the smoke tests.

## Development Checks

TypeScript workspace:

```powershell
corepack pnpm -r typecheck
corepack pnpm --filter @halo/api test
```

Qt desktop client (builds with warnings as errors, then runs its Qt Test suites and `qmllint`):

```powershell
Set-Location apps/desktop-qt
scripts\check.ps1
```

Native mobile project on Windows:

```powershell
Set-Location apps/mobile
.\gradlew.bat :composeApp:compileCommonMainKotlinMetadata
.\gradlew.bat :composeApp:compileTestKotlinIosSimulatorArm64
python -m unittest discover -s fixtures/tests -v
```

Apple framework, host-bridge, and XCUITest verification require macOS or an iOS CI runner.

## Additional Documentation

- [Halo's website](https://halo.lastprojects.com) and [guides](https://lastprojects.com/docs/halo); questions to [info@lastprojects.com](mailto:info@lastprojects.com)
- [`apps/desktop-qt/README.md`](apps/desktop-qt/README.md): Qt desktop client layout, video and HDR, check runs and packaging
- [`apps/mobile/README.md`](apps/mobile/README.md): native client architecture and platform verification
- [`apps/mobile/fixtures/README.md`](apps/mobile/fixtures/README.md): local authentication and ranged-media fixtures

## Scope and Content

Halo is a client and synchronization service. It does not bundle content, host media, include a torrent engine, or grant access to third-party services. You are responsible for the addons and providers you configure and for following their terms and applicable law.

There is deliberately no browser web app. Browser playback of the MKV/HEVC
streams debrid providers serve is fractured (no MKV demuxing in Firefox,
hardware-dependent HEVC everywhere), which is the same wall Stremio's web client
hits. Desktop is a native client with an embedded player instead, and it plays
everything. `packages/core` and the API are client-agnostic, so nothing here
blocks a web client if that ever changes.
