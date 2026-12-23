<div align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset=".github/halo-logo-dark.png">
    <img
      src=".github/halo-logo-light.png"
      alt="Halo logo"
      width="180"
      height="180"
    >
  </picture>

  <h1>Halo</h1>

  <p>
    <strong>Stream it your way.</strong>
  </p>

  <p>
    Halo is a media center with native apps for Windows, Linux, Android, Android TV and iOS. Bring your own addons, watch or download for later, and keep everything on your device: no server or account needed. Running a home lab? Connect a server of your own to play your files and pick up on any device.
  </p>

  <p>
    <a href="https://github.com/xMags/Halo/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/xMags/Halo?style=for-the-badge&labelColor=20232a&color=0A84FF&label=release"></a>
    <img alt="Platforms" src="https://img.shields.io/badge/platforms-Android%20%7C%20Android%20TV%20%7C%20iOS%20%7C%20Linux%20%7C%20Windows-0A84FF?style=for-the-badge&labelColor=20232a">
    <img alt="Addon protocol" src="https://img.shields.io/badge/addons-Stremio%20protocol-8B5CF6?style=for-the-badge&labelColor=20232a">
    <img alt="Playback" src="https://img.shields.io/badge/playback-libmpv-16A34A?style=for-the-badge&labelColor=20232a">
    <img alt="Server" src="https://img.shields.io/badge/server-optional-F97316?style=for-the-badge&labelColor=20232a">
    <img alt="Status" src="https://img.shields.io/badge/status-active%20development-EAB308?style=for-the-badge&labelColor=20232a">
  </p>

  <p>
    <a href="https://halo.lastprojects.com">Website</a> ·
    <a href="https://lastprojects.com/docs/halo">Guides</a> ·
    <a href="#download">Download</a> ·
    <a href="#do-you-need-a-server">Do You Need a Server?</a> ·
    <a href="#why-halo">Why Halo</a> ·
    <a href="#features">Features</a> ·
    <a href="#project-status">Project Status</a> ·
    <a href="#architecture">Architecture</a> ·
    <a href="#quick-start">Quick Start</a> ·
    <a href="#client-development">Client Development</a>
  </p>
</div>

<p align="center">
  <img src=".github/screenshots/halo-tv-desktop-phone.webp" alt="Halo on a TV, a desktop and a phone: the TV and phone show Home, the desktop shows a series page with its episodes and sources" width="900">
</p>

<p align="center"><sub>Halo on Android TV, Windows and Android, shown with sample data.</sub></p>

## Download

Halo 2.0.0 is available for Windows, Linux, Android and Android TV.

| Platform | Download | Requirements |
| --- | --- | --- |
| Windows | [Halo_2.0.0_x64-setup.exe](https://github.com/xMags/Halo/releases/download/v2.0.0/Halo_2.0.0_x64-setup.exe) | Windows 10 or 11, 64-bit Intel or AMD |
| Windows on ARM | [Halo_2.0.0_arm64-setup.exe](https://github.com/xMags/Halo/releases/download/v2.0.0/Halo_2.0.0_arm64-setup.exe) | Windows 11 on ARM. Not tested on an ARM device |
| Linux | [Halo_2.0.0_x86_64.AppImage](https://github.com/xMags/Halo/releases/download/v2.0.0/Halo_2.0.0_x86_64.AppImage) | Most 64-bit Intel or AMD distributions since 2022 (glibc 2.35 or newer) |
| Android | [Halo_2.0.0_android-arm64.apk](https://github.com/xMags/Halo/releases/download/v2.0.0/Halo_2.0.0_android-arm64.apk) | Android 8.0 or newer, arm64 |
| Android TV and Fire TV | [Halo_2.0.0_android-tv.apk](https://github.com/xMags/Halo/releases/download/v2.0.0/Halo_2.0.0_android-tv.apk) | Android 8.0 or newer |

Release notes, checksums and every earlier version are on the [releases page](https://github.com/xMags/Halo/releases); the newest one is always at [releases/latest](https://github.com/xMags/Halo/releases/latest).

- **Windows:** the installer is not code-signed, so SmartScreen may warn before it runs. Choose "More info", then "Run anyway". It installs for your user only and updates itself. Video plays through mpv's official `libmpv` build ([source](https://github.com/shinchiro/mpv-winbuild-cmake)), GPL like Halo itself.
- **Coming from Windows 1.1.0:** Halo 2.0.0 is a rebuilt app that installs beside it, then offers to remove it. Removing it also deletes the videos it downloaded.
- **Windows on ARM:** this build has not been tested on an ARM device. If it doesn't work for you, [Halo 1.1.0](https://github.com/xMags/Halo/releases/download/v1.1.0/Halo_1.1.0_arm64-setup.exe) stays available, without further updates.
- **Linux:** allow the AppImage to run as a program, then open it. It adds itself to your app list and updates itself. This is the first Linux release, so expect rough edges.
- **Android:** open the APK and allow installs from your browser or file manager when asked. It is signed with Halo's own key, not distributed through a store. Halo 2.0.0 installs as a new app: sign in to it, then uninstall the old one. Downloads don't carry over, and without an account neither do your library and addons.
- **Android TV and Fire TV:** use the TV APK. The TV app is an early alpha.
- **iOS:** there is no packaged build, because I don't have an Apple device to build and test it on. You can build it yourself; see [Client Development](#client-development).

To start right away, open Halo and choose **Continue without an account**. You can also sign in with a Magneto account, or to [a server of your own](#do-you-need-a-server).

> [!IMPORTANT]
> Halo is under active development. The API between the apps and the server is not yet promised to stay stable across versions.

## Do You Need a Server?

**Not for personal use.** Without an account, Halo runs entirely on your device: it asks your addons itself, and keeps your library, watch history and downloads there. There is nothing to host or set up.

What to use depends on what you want:

| You want to | Use |
| --- | --- |
| Watch on your own device | Just the app |
| Play your own films and TV from a home lab, and share them with your household | [Last Media Server](https://github.com/xMags/last-media-server) |
| Only sync addons, library and progress between devices | Halo's own server, in this repository: see [Quick Start](#quick-start) |

### Last Media Server for a home lab

[Last Media Server](https://github.com/xMags/last-media-server) is a separate open-source project that runs as one Docker container. Point it at your media folders and your own files show up in Halo as sources. It is managed from a browser, and gives each person an account that keeps their library, progress and settings in sync.

- **Add it as an addon:** create a Halo key in its console and paste the address into Halo's addons. This works without an account.
- **Sign in to it:** choose **Use your own server** in Halo and enter your server's address followed by `/halo`. This needs Halo 2.0.0 or newer, and an address with https unless the server is on the same PC.

> [!WARNING]
> Last Media Server is an early alpha and its security has not been tested. Be careful about opening it to the internet.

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

One library for everything you watch, across every screen, filled by the addons you choose.

- **Bring your own addons.** Catalogs, streams and subtitles come from addons that implement the [Stremio addon protocol](https://github.com/Stremio/stremio-addon-sdk/blob/master/docs/protocol.md), so the addons you already use work as they are.
- **Seamless across devices.** Signed in, your library, watch progress, addon order and playback preferences follow you, so a film paused on the phone resumes on the PC.
- **No account or server required.** Use Halo entirely on one device, and sign in only when you want sync.
- **A server that stays small, if you want one.** Halo's own holds accounts, addons and progress, and never stores or relays video, so it runs comfortably on modest hardware.

## Features

### Playback

- A real player, not a browser tab: every Halo app plays through libmpv, so the MKV and HEVC streams providers serve play as they are, with HDR on Windows.
- Choose the audio track, set a first and second language for sound and subtitles, and style embedded or external subtitles your way.
- Playback picks up where it stopped, on whichever device you open next, and moves on to the next episode, from your downloads when it is saved.
- Jump between chapters when a video has them.
- Every stream your addons find, grouped from 4K down, with filters.

### Explore

- Search movies, series and people (actors, directors and writers), or paste a title's link to open it directly. Without an account, people search uses your own free TMDB key, kept on the device.
- Play, save, download or watch the trailer from each title's page, and open anyone in the credits.
- Your library of saved titles and watch history, sorted the way you like.
- Preview an addon before you install it, and turn off any you don't want.

### Downloads

- Download to Windows, Linux, Android or iOS. Transfers continue in the background and resume after a restart.
- On the desktop, each title gets its own folder, with its logo and art saved beside the video, so downloads look right offline.

### Every screen

- The mobile app adapts to phones and tablets, in either orientation.
- Light and dark themes on phones, tablets, Windows and Linux.
- Android TV and Fire TV, with the remote alone; sign in by scanning a QR code with your phone. Early alpha.

### Halo's own server (optional)

- Local accounts, or sign-in through your OpenID Connect provider.
- Administrators can install addons for everyone without revealing their addresses.
- No admin page: shared addons and users are managed through the API (`/addons/global` and `/users`).
- SQLite storage and a Docker image, with nothing else to run.

> [!NOTE]
> Halo does not provide media, debrid access, or addon credentials. Availability and performance depend on the addons and providers you configure.

## Project Status

| Component | Current status | Implementation |
| --- | --- | --- |
| `apps/mobile` | The mobile app for Android and iOS, on phones and tablets: browsing, playback, sync, settings and offline downloads. | Kotlin Multiplatform, Compose Multiplatform, Ktor, libmpv |
| Android TV | Early alpha. The TV app for Android TV and Fire TV, in the same APK as the mobile app. | Kotlin, Compose Multiplatform, libmpv |
| `apps/desktop` | The desktop app for Windows and Linux: browsing, search, people, playback (HDR on Windows), sync, settings and offline downloads, with or without an account. | Qt 6, QML, C++, libmpv |
| `apps/api` | The optional self-hosted server: local or OpenID Connect sign-in, SQLite storage, addon resolution and per-user sync. | Node.js 22, Hono, Drizzle ORM, SQLite |
| `packages/core` | Shared addon protocol types, addon client, subtitle tools and the TypeScript API client. | TypeScript |

The mobile apps need Android 8.0 (API 26) or iOS 15.1 or newer.

## Architecture

```mermaid
flowchart LR
    addons["Stremio-compatible addons<br/>catalogs, metadata, streams, subtitles"]
    api["Halo API, optional<br/>authentication + addon resolution + sync"]
    db[("SQLite<br/>users + library + watch state + settings")]
    mobile["Native mobile client<br/>Android + iOS"]
    desktop["Desktop client<br/>Windows + Linux"]
    provider["Media provider<br/>direct stream or download"]

    mobile <--> api
    desktop <--> api
    api <--> db
    api <--> addons
    mobile -->|play or download| provider
    desktop -->|play or download| provider
```

The API resolves installed addons and returns normalized results to authenticated clients. Without an account there is no API in between: the app asks the addons itself and keeps everything on the device. Either way, once a stream is selected, playback and downloads use the provider URL directly. Only account and synchronization data are persisted by Halo.

### Repository layout

```text
apps/api/             Hono API, authentication, SQLite schema, and addon fan-out
apps/desktop/         Qt and C++ desktop client with a native mpv player
apps/mobile/          Compose Multiplatform client for Android, iOS and Android TV
packages/core/        Shared TypeScript addon and API contracts
```

## Quick Start

This sets up Halo's own server, for syncing between devices. To just use Halo, [download an app](#download) and continue without an account.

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

Each app has a default server built in when it is compiled, from `HALO_SERVER_URL` in its git-ignored `.env.local`: copy [`apps/desktop/.env.example`](apps/desktop/.env.example) or [`apps/mobile/.env.example`](apps/mobile/.env.example). It must be an https address, or http on the same machine. On the desktop, an environment variable of the same name overrides it at run time.

To reach another server, choose **Use your own server** when signing in. For a development server on this machine that is `http://localhost:8787` on the desktop, or `http://10.0.2.2:8787` from the standard Android emulator. A physical device can sign in with a username and password at the machine's LAN address; single sign-on needs https.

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
- mpv's official `libmpv-2.dll` build on Windows, placed as described in [`apps/desktop/vendor/README.md`](apps/desktop/vendor/README.md)

Build, test and run on Windows:

```powershell
Set-Location apps/desktop
scripts\build-qt.ps1    # once: builds Qt 6.10.3 with Halo's text patches
scripts\check.ps1
.\build\windows-msvc-release\HaloPlayer.exe
```

On Windows the app builds against that patched, static Qt, linked into the executable (see [`apps/desktop/third_party/qt/README.md`](apps/desktop/third_party/qt/README.md)); `HALO_QT_DIR` names another kit. On Linux, run `scripts/check.sh`. `scripts/package.ps1` builds the Windows installer. See [`apps/desktop/README.md`](apps/desktop/README.md) for the layout, HDR, the self-tests and the smoke tests.

## Development Checks

TypeScript workspace:

```powershell
corepack pnpm -r typecheck
corepack pnpm --filter @halo/api test
```

Qt desktop client (builds with warnings as errors, then runs its Qt Test suites and `qmllint`):

```powershell
Set-Location apps/desktop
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
- [`apps/desktop/README.md`](apps/desktop/README.md): Qt desktop client layout, video and HDR, check runs and packaging
- [`apps/mobile/README.md`](apps/mobile/README.md): native client architecture and platform verification
- [`apps/mobile/fixtures/README.md`](apps/mobile/fixtures/README.md): local authentication and ranged-media fixtures

## Scope and Content

Halo is a client and synchronization service. It does not bundle content, host media, include a torrent engine, or grant access to third-party services. You are responsible for the addons and providers you configure and for following their terms and applicable law.

There is deliberately no web app. Browsers cannot reliably play the MKV and HEVC streams providers serve, so every Halo app is native, with a real player that plays them as they are. `packages/core` and the API do not depend on any one client, so a web client stays possible if that ever changes.
