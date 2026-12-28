# Halo (Qt)

Qt 6 / QML / C++ desktop client, released from Halo 2.0.0 on for Windows x64
and Linux x86_64. It replaced the Tauri client (Windows 1.1.0, whose code has
left the repository). It works signed in, or without an account: then the
add-on list (its links sealed with the system's data protection), library,
watch history and settings live in the app's local data folder (`device/`),
add-ons are asked directly, and people search uses the viewer's own TMDB key.
Signing in moves all of it, downloads included, into the account.

It covers Home, title pages, "See all", people pages, the sources sheet,
the player (controls, audio and subtitle tracks, subtitles from the add-ons
matched by the file's hash, the subtitle style, next episode, HDR), Downloads
(a C++ engine with range resume and a sealed request vault, offline
playback), Library, History, Search (the reveal-once results board, library
matches, recent searches, pasted links, ids and magnets), Settings (account,
theme, playback, add-ons, download folder), Discord presence, the three ways
of signing in (OIDC, local accounts, sign-in add-ons) and an installer that
updates the app.

## How video is shown

One window. The picture is an item in the Qt Quick scene (`VideoSurface`,
`player/render/`): mpv draws each frame through its render API
(`vo=libmpv`) into a texture on the window's own graphics device, Direct3D 11
on Windows and OpenGL elsewhere, which the scene samples without a copy. Everything drawn later in
the scene is drawn over the video, and the item sits below the title bar like
any other item. Hardware decoding stays on (`d3d11va`).

On Windows the window keeps its native frame (shadow, snapping, resize
borders) but hands the caption area to the app, which draws its own 32 px
title bar (`platform/window/`, `AppWindow`). On Linux the system title bar
stays.

**HDR** (Windows): the app asks Qt Quick for an HDR10 swapchain
(`QSG_RHI_HDR=hdr10`); Qt keeps SDR where the display has HDR off. On an
HDR10 window mpv writes PQ in BT.2020 for the display to tone-map
(`target-trc=pq`, `target-prim=bt.2020`, `hdr-reference-white` at Windows' SDR
white; never `target-peak`, which scaled every level down), into a 10-bit
texture. The whole scene, popups included (the overlay is moved into it), is
drawn into one layer, and the HDR compositor (`ui/shaders/hdr_compositor.frag`)
blends it with the video in linear light and encodes PQ once, with the UI at
the SDR white level. Measured on an HDR display through desktop duplication:
patches encoded at 100, 203, 400 and 1000 nits arrive at 103, 205, 409 and 1026
nits, and the UI's white at the 120-nit SDR white. The swapchain's format is
fixed when the window first shows: a window that opens on an SDR display stays
SDR when moved to an HDR one until the next start.

## Layout

Each folder is one library with its own include root, so a library cannot
include what it does not link.

| Path | Target | May use | What |
| --- | --- | --- | --- |
| `core/` | `halo_core` | QtCore, QtNetwork | Everything that is not user interface or a platform call: `error/` (`Error`, `Result`), `net/` (`HttpTransport`, its QtNetwork implementation), `api/` (`HaloClient` and its DTOs), `auth/` (local and OIDC sessions, the loopback listener, PKCE, `SessionManager`, the sign-in add-on contract), `secrets/` (system credential store), `rules/`, `subtitles/`, `search/`, `browse/` and `history/` (the rules shared with `packages/core` and the mobile app, held to the vectors in `packages/core/test/vectors`), `sync/` (preferences, synced settings, repositories, the watch outbox), `downloads/` (naming, redirect and containment rules, the engine, and `DownloadService`, the engine on a thread of its own that the app talks to: reads come from a copy, `start` and a few file checks wait for the engine thread, the rest is queued), `diagnostics/` (`CrashLog`), `art/` |
| `player/` | `halo_player` | QtCore | `mpv/`: `MpvApi` (libmpv loaded at run time), `MpvHandle` (owns the handle), `MpvPlayer` |
| `player/render/` | `halo_video` | QtQuick (and GuiPrivate on Windows) | `VideoSurface`, the video item, and its `VideoRenderer` per graphics API (`d3d11/` on Windows, `gl/` elsewhere); `RepaintRelay` carries mpv's frame callbacks to the item |
| `platform/window/` | `halo_window` | QtCore, QtGui | `AppWindow` (the one window's frame, state and title-bar moves) and its Windows and generic implementations |
| `platform/protect/` | `halo_platform_protect` | QtCore | Sealing small secrets for this user (DPAPI on Windows); the download request vault uses it |
| `platform/instance/` | `halo_platform_instance` | QtCore, QtNetwork | One Halo per session (a named mutex or lock file) and the local-socket hand-over a second launch uses to bring the first forward |
| `platform/process/` | `halo_platform_process` | QtCore | Refusing other programs' hook DLLs (the first thing `main` does) and recording unhandled exceptions to `crash.log` |
| `platform/update/` | `halo_platform_update` | QtCore | The installed app's updates through Velopack (Windows; nothing elsewhere) and finding the retired Halo app it replaces |
| `app/` | `halo_app`, `halo` | Qt Quick | QML module `Halo.App` (C++ types for QML): `theme/` (palette, `ThemeContext`, the `HaloTheme` attached type, fonts), `icons/` (tinting image provider), `navigation/` (`Navigator`), `auth/` (`AppSession`, `SignInController`), `art/`, `models/` (what the pages read: home, detail, sources, playback, tracks, downloads, library, history, search, settings), `diagnostics/` (self-tests), `main.cpp` |
| `ui/` | `halo_ui` | QML only | QML module `Halo.Ui`: `controls/` (buttons, fields, menus, dialog, ...), `components/` (art, poster card, medal, shelf, grid, `Breakpoints`), `shell/` (title bar, nav rail, glows), `pages/` (the gallery, sign-in, home, detail, catalog, sources, player, downloads, library, history, search, settings) |
| `tests/` | `tst_*` | Qt Test | One folder per library |
| `cmake/` | | | `HaloTargets.cmake` (`halo_add_library`, `halo_add_test`), `QtKeychain.cmake` and `Velopack.cmake` (pinned fetches), `ApplyPatch.cmake` |
| `third_party/mpv/include` | | | mpv client API header, tag `v0.42.0` (ISC licence). libmpv itself is not vendored |
| `third_party/qtkeychain` | | | The patch `cmake/QtKeychain.cmake` applies to QtKeychain: a job queue for each thread that asks, since on Linux the GUI and the downloads both do |

Types from the lower libraries reach QML through `app/qml/ForeignTypes.h`;
those libraries do not know QML exists.

## Build and check

Needs Qt 6.8+ (built against 6.10.3), CMake 3.25+, Ninja and git (QtKeychain
is fetched at a pinned commit on the first configure).

**Windows** (Visual Studio with the C++ tools; libmpv is taken from
`vendor/mpv/libmpv-2.dll` when present (see `vendor/README.md`), or
`-DHALO_MPV_LIBRARY`):

```powershell
scripts\build-qt.ps1         # once: Qt 6.10.3 with Halo's text patches
scripts\check.ps1            # configure, build, test (release)
scripts\check.ps1 -Debug
.\build\windows-msvc-release\HaloPlayer.exe [file-or-url]
```

The Windows build uses a patched, static Qt kit, `C:\Qt\6.10.3-halotext`:
the patches change how text is drawn (`third_party/qt/README.md`), and Qt is
linked into each executable, so the installed app is the executable, libmpv,
the subtitle fonts and the C++ runtime. `HALO_QT_DIR` names another kit; an
unpatched one builds, with a warning, but its text does not look like Halo's,
and a shared one is deployed beside the executable by windeployqt.

**Windows on ARM** is built on an x64 PC (Visual Studio also needs the ARM64
C++ tools, and `vendor/mpv-arm64` its two files):

```powershell
scripts\build-qt.ps1 -Arch arm64    # once, after the x64 kit, whose tools it uses
scripts\check.ps1 -Arch arm64       # the app alone, in build\windows-msvc-arm64-release
```

An x64 PC cannot run the result, so no test covers it: run the x64 checks for
the shared code, and try the app on a real ARM PC.

Tests never show a window. `tst_app_window_win`, which checks the real
window's steps into and out of fullscreen, needs one, so it skips itself
unless `HALO_DESKTOP_TESTS=1` is set.

**Linux** (Ubuntu 26.04):

```sh
sudo apt install build-essential cmake ninja-build git pkg-config \
  qt6-base-dev qt6-declarative-dev qt6-declarative-dev-tools \
  qml6-module-qtquick qml6-module-qtquick-window qml6-module-qtqml \
  qml6-module-qtqml-workerscript qml6-module-qtquick-templates \
  qt6-image-formats-plugins qt6-shadertools-dev libsecret-1-dev libmpv2
scripts/check.sh             # or: scripts/check.sh --debug
./build/linux-gcc-release/halo
```

`HALO_BUILD_DIR` moves the build folder (worth it under WSL, where the source
is on a Windows drive). Video is drawn through mpv's OpenGL render API on Qt
Quick's own context (`player/render/gl/`), SDR only, so Wayland and X11 both
work. On a machine without a GPU (a virtual machine, WSL's software renderer)
`HALO_MPV_SOFTWARE_GL=1` lets mpv draw on it.

"Checks pass" means the check script exits 0: everything builds with warnings
as errors, the Qt Test suites pass, and `qmllint` reports no warning
(`.qmllint.ini`). The presets in `CMakePresets.json` (`windows-msvc-debug`,
`windows-msvc-release`, `linux-gcc-debug`, `linux-gcc-release`) are what the
scripts use.

Format with `clang-format -i` (`.clang-format`); `.clang-tidy` holds the
project's checkable C++ rules: `clang-tidy -p build/<preset> <file.cpp>`.

`--player [file-or-url]` plays a file in the app's own player controls,
without signing in (mpv's generated test pattern when no file is given).
`HALO_LIBMPV` overrides where libmpv is loaded from (not when the app runs
as administrator); `HALO_MPV_LOG=<file>` writes mpv's verbose log. Keys:
Space, Left/Right (the step chosen in Settings; 3 s with Shift), Up/Down
(volume), M, F, Z, `?` (the keys' card), Esc.

**The server** the app signs in to is built in: the CMake cache variable
`HALO_SERVER_URL`, which defaults to `HALO_SERVER_URL` of the git-ignored
`.env.local` (copied from `.env.example`) when that file is there. The environment variable of
the same name overrides it at run time (used to point a run at the fixture
server, `http://127.0.0.1:18790`). A server on this PC may use http; any other
must use https. The app refuses to start without a usable address.

**Where things are kept**: preferences and the last self-hosted server in
`%APPDATA%\Last Projects\Halo.ini`; the session in the system credential
store (Windows Credential Manager, the Secret Service on Linux) under the
service name `Halo`. Without a credential service the session lives in
memory only and the person signs in at the next start; nothing is ever written
to a plain file.

A download's source address and headers (which can carry a debrid key) are
sealed in a per-job vault file: by DPAPI on Windows; on Linux the request
itself is kept in the Secret Service and the file only names it
(`platform/protect/KeyringProtector`). Without a keyring the requests live in
memory, so an interrupted download cannot resume after a restart (logged once
under `halo.downloads.keyring`).

**Links**: the installed app answers `halo:` links on Windows, so another app
can open a title (`halo://open/movie/<id>`, `halo://open/series/<id>`) or play a
file one of the account's add-ons serves
(`halo://play/movie/<id>?file=<file id>`,
`halo://play/series/<id>?video=<episode id>&file=<file id>`). The file is the
source whose address has the file's id in its path; when none does, the sources
sheet stays open to choose from. `--link=<link>` follows one by hand
(`core/links/HaloLink.h`).

Check runs (`--smoke`, `--selftest`, `--snapshot`, `--open`, `--open-sheet`,
`--search`, `--gallery`, `--player`) keep all of that under `Halo-check`
instead, so a test sign-in never becomes what a normal launch restores.
`HALO_PROFILE=<name>` (letters, digits, dashes) puts any run under
`Halo-<name>`.

`HALO_LOG=<file>` writes the application's messages to a file (a Windows build
has no console). `--snapshot <file> [--snapshot-after <ms>]` saves a picture of
the window, video included, and exits. The window opens only once the first page is in
place (4 s at the latest).

**Local sign-in add-ons**: a git-ignored `local/desktop/` at the repository
root with an `addons.cmake` (it sets `HALO_LOCAL_ADDON_SOURCES` and
`HALO_LOCAL_ADDON_TESTS`) is compiled into `halo_core`, and its
`installedSignInAddons` replaces the empty public one (`core/auth/SignInAddon.h`).
Without the folder the build carries none.

## Self-test

```powershell
HaloPlayer.exe --player --selftest <output-folder> [--sub <subtitle-file>] [file-or-url]
HaloPlayer.exe --player --selftest <output-folder> --pacing <seconds> [file-or-url]
```

The first form plays, pauses, seeks, changes volume and speed, loads the
subtitle, then moves, resizes, maximizes and fullscreens the window 50 times,
checking after each that the video item fills the window below the title bar.
It saves `video.png` (mpv's frame), `window.png` (the whole window) and
`selftest.json` (every step, plus mpv's decoder, output and frame counters),
prints one `SELFTEST` line and exits 0 only when nothing failed. The second
form only plays for the given time and fails when more than 0.1% of frames
were dropped or shown late.

The window moves on the real desktop while it runs.

## Gallery

```powershell
HaloPlayer.exe --gallery [--theme light|dark|system]
HaloPlayer.exe --gallery --selftest <output-folder>
```

The first form opens the shell with a page showing every control and
component with placeholder data; the choice at the top switches theme. The
second saves pictures of it at content widths 900, 1200 and 1600 in both
themes, the open menus, list and dialog, and the closed navigation pane, and
prints one `SELFTEST` line. The width is the content column's, as the design
measures it. `build/gallery/` is where to put them. The window moves on the real desktop while it runs.

Colours come from `app/theme/Palette.*`, the app's design tokens (first
taken from the retired Tauri client's `tokens.css`); `tst_app_theme` checks
every token holds a colour in both schemes. Sizes of the controls are held
by `tst_ui_metrics`.

## Sign-in smoke test

Needs the fixture server (`corepack pnpm --filter @halo/api dev:fixtures` from
the repository root, which serves `admin` / `fixture-pass`):

```powershell
$env:HALO_SERVER_URL = "http://127.0.0.1:18790"
foreach ($phase in "signin", "restore", "signout", "none") { HaloPlayer.exe --smoke $phase }
```

One phase per launch, so "still signed in after a restart" is a real restart:
`signin` signs in through the sign-in controller, `restore` expects the saved
session to bring the app up by itself, `signout` signs out, `none` expects no
saved session. Each prints one `SMOKE` line and exits 0 when it held. The
session goes through the real credential store, so `signout` leaves the
machine as it was found.

## More smoke phases

Every check run (`--smoke`, `--selftest`, `--snapshot`, `--autoplay`, `--player`, `--open-sheet`, `--open`, `--search`) starts with the player muted, so running them makes no sound. A normal launch keeps its own volume.

With the fixture server running (`dev:fixtures`, add `--media <file>` for the
ones that play), each phase is one launch and prints one `SMOKE` line:

| Phase | What it does |
| --- | --- |
| `browse` | Home rows, a title page, its sources, a "See all" grid |
| `play` | Plays the first source, chooses an add-on subtitle, stops, reads the saved position back from the server |
| `download` | Saves a source, waits for it, plays the saved file with its saved subtitle on, deletes it (set `HALO_DOWNLOADS` to a scratch folder) |
| `library` | Adds a title to the library, finds it, removes it; plays one into the history, finds it, forgets it |
| `search` | Searches for a known title, then reads a magnet and a web link as cards |
| `volume` | Plays, sets the volume slider to 40 and reads the Windows mixer session back (Windows only) |
| `paging` | Opens the first pageable Home row as a "See all" grid and pages it to the end (`HALO_SMOKE_TITLES` sets how many titles it must reach). Needs `dev:fixtures --passthrough`: the canned catalogs ignore `skip` and never page |
| `playheaders` | Plays `HALO_SMOKE_URL` with a stream's own request headers; point it at a local server that records what it is sent, and check there that `X-Halo-Check` arrived |
| `playerror` | Plays a file that cannot be opened and checks the player reports why |
| `playstatus` | Offers a small video link (`HALO_SMOKE_URL`) and checks it is held back as a "not ready" status clip |
| `notready` | Needs `--media` under 8 MiB, so every source is a status clip: clicks Try again and Choose another source with the pointer, then checks a menu left open is gone in the next video |
| `limits` | Needs `--plays 1 --screens 1` on a fresh fixture server: another screen takes over, Watch here instead goes on from the same place, and at the end the next episode says why it cannot play |
| `scrub` | Plays and checks a hover-preview frame arrives from the second mpv instance |
| `addons` | Takes an add-on for everyone off your own Home and puts it back, then turns it off for you and on again, checking Home's add-on list and the synced settings each time |
| `addonchange` | Changes your own configurable add-on to a configured address and back, checking it keeps its place and its hidden catalogs |
| `settings` | Turns a synced setting off, reads it back from the server, restores it |
| `device` | From a signed-out check profile: continues without an account, adds the fixture catalogs as its own add-on and keeps a library entry on this PC |
| `devicemove` | After `device`: opens the sign-in page over Halo without an account, signs in as `admin`, and checks the entry moved into the account. The fixture server accepts its own hosted add-on, so it moves too; a real server refuses a loopback address, which then alone stays on the PC |

`--open <section>` (or `<type:id>`) and `--search <text>` open a page for
`--snapshot`. `--check <action>` shows a state no other check run reaches:
`delete-all` (the Downloads confirmation), `title-menu` (the shared poster
menu), `controls` (the player controls pinned, with `--player`; `player-audio`,
`player-subtitles`, `player-appearance`, `player-chapters` and `player-speed` open that menu,
`player-keys` the keys' card) and
`sheet-filter-hd` (the sources sheet with a filter that matches nothing, with
`--open-sheet`), `own-server` and `own-server-password` (the sign-in form for a server of your own, on each tab, from a signed-out profile) and `soak` (tours the pages every 1.2 s until the run ends, for
watching memory) and `browse-soak` (searches a word, opens its first three
results, then the next word, every 2.5 s: new posters and backdrops all the
way, as a person browsing sees; run it against the fixture server's
`--passthrough` add-ons for real pictures). `--size WxH` sets the window's client size (the window
adds the 38 px caption area; `1600x900` with
`QT_ENABLE_HIGHDPI_SCALING=0` gives a 1600x938 window).
Check runs open past the right edge of the desktop, below every other
window, so they do not cover what you are doing (`HALO_CHECK_ON_SCREEN=1`
opens them on the desktop instead: a window on no display renders no video, so
a picture with the video in it, or an HDR swapchain, needs it); only `--selftest` moves the
window on screen. They are activated once as they open and hand the
keyboard focus straight back (a window Qt never saw active crashed inside
Qt's Windows platform while shutting down after video played in it). Two real launches check the single-instance rule: the second
ends at once and the first comes forward.

## Install and package

`cmake --install build/windows-msvc-release --prefix <folder>` makes a runnable
folder (`bin/` with the executable, Qt linked into it, libmpv, the C++ runtime
and the subtitle `fonts/`). Use the cmake Visual Studio ships when none is on
the PATH.

**Windows releases** are made with [Velopack](https://velopack.io) (MIT):
`scripts\package.ps1` runs the checks, installs to `build\package\stage` and
packs that with `vpk` (installed at the library's version into `build\tools`
on first use; needs the .NET SDK). It publishes nothing. `build\package\releases`
then holds what a GitHub release carries: `Halo-win-Setup.exe`, the full
package, a delta from the newest published release (`-NoDelta` skips it), the
feed `releases.win.json` and a portable zip; `build\package\Halo_<version>_x64-setup.exe`
is the installer under the name the product site links. The app's folder
carries the licences of everything in it in `licenses/`:
`packaging/licenses/NOTICE.txt` lists the parts and their sources, Qt's come
from the kit, and libmpv's and its libraries' are in
`packaging/windows/licenses`.

`scripts\package.ps1 -Arch arm64` makes the release for Windows on ARM in
`build\package-arm64`, after the x64 checks. It is packed in the channel
`win-arm64` (`releases.win-arm64.json`, `Halo-win-arm64-Setup.exe`), so an
installed app is only offered builds for its own kind of PC.

The installer is one click and needs no administrator rights: it installs
for the person running it, into `%LOCALAPPDATA%\Halo`, with desktop and
Start menu shortcuts and an entry in Apps & features. The installed app checks the
repository's releases (`HALO_UPDATE_FEED`, a CMake cache variable) 30 s after
it starts and every 6 hours, downloads a newer one in the background, and
offers "Restart to update" in the title bar and in Settings; a release it
downloaded is otherwise applied the next time it starts. A build folder or a
check run never updates. `HALO_UPDATE_FEED` in the environment points a run at
another feed, such as a folder `vpk pack` wrote, to try an update locally.
The retired Halo 1.1.0 (installed for all users) is not replaced in place:
the app asks once whether to remove it, and Settings offers it while it is
there. Its own uninstaller leaves its downloads and data behind, and this app
cannot use them, so once an uninstall started from Halo has removed it, Halo
deletes the files 1.1.0's download list names, its folders under
`moe.ditto.halo.desktop` in app data, and its download folders when they are
left empty. Other files in those folders stay.

Publishing a release uploads `build\package\releases` to a GitHub release
(`vpk upload github --repoUrl https://github.com/xMags/Halo --outputDir build\package\releases --token <token> --tag v<version>`);
the app finds its updates in the ten newest releases that carry the feed, so
a release with only the Android app does not hide them.

A release carries every channel under one tag: upload Windows first, as
above (a draft unless `--publish`), then add Windows on ARM (`--outputDir
build\package-arm64\releases --channel win-arm64 --merge`) and Linux to the
same release, the latter with
`vpk upload github --repoUrl https://github.com/xMags/Halo --outputDir build/package-linux/releases --channel linux --token <token> --tag v<version> --merge`
(from the build image, or any machine with vpk at the library's version),
and attach the versioned files for the product site
(`Halo_<version>_x64-setup.exe`, `Halo_<version>_arm64-setup.exe`,
`Halo_<version>_x86_64.AppImage`). Merging
into a draft has not been tried yet: if vpk does not find the draft, publish
the Windows upload first.

**Linux releases** are an AppImage packed with Velopack, built in Docker on
Ubuntu 22.04 (glibc 2.35), so it runs on distributions from about 2022 on:
`scripts\package-appimage.ps1` on Windows (Docker Desktop) or
`scripts/package-appimage.sh` on Linux. The build image
(`packaging/linux/Dockerfile`) builds Qt 6.10.3 (shared, without the Windows
kit's patches) and libmpv with FFmpeg, libass, libplacebo and dav1d from
source at pinned commits; the first run takes most of an hour, later ones
reuse it and keep the build tree in the `halo-linux-build` volume.
`packaging/linux/package.sh` then runs the checks under a virtual display
(`-NoCheck`/`--no-check` skips them), installs into an AppDir, collects the
libraries, Qt plugins and QML modules with linuxdeploy, refuses anything that
needs a glibc newer than 2.35, and packs it with `vpk`.
`build/package-linux/releases` then holds `Halo.AppImage`, the full package
and the feed `releases.linux.json`; `build/package-linux/Halo_<version>_x86_64.AppImage`
is the same file under the name the product site links. The AppImage carries
the licences of what it bundles in `usr/share/licenses` (Halo's, Qt's, and
libmpv's and its libraries', kept by the build image) and `usr/share/doc`
(each system library's, added by linuxdeploy). What a desktop always has comes from the
system, not the AppImage: glibc, GL, X11 and Wayland, fontconfig and
FreeType, HarfBuzz and FriBidi, GLib, OpenSSL and the keyring's libsecret.
libmpv plays through PulseAudio (which PipeWire also serves) or ALSA. It is
built without mpv's own windows (X11, Wayland, DRM): Halo hands mpv no
display, so only FFmpeg's copy-back hardware decoders can apply.

The AppImage updates itself from the same feed as Windows, on Velopack's
`linux` channel (`platform/update/velopack`, shared with Windows): a release
downloads in the background and replaces the file in place at the next start
or on "Restart to update"; a file in a folder the person cannot write asks for
an administrator's password (`pkexec`). Velopack adds no menu entry on Linux,
so a start from the AppImage writes its own (`platform/update/AppImageEntry`):
`~/.local/share/applications/LastProjects.Halo.desktop` and its hicolor
icons, rewritten when the file moves, hidden once it is deleted (`TryExec`),
and left out when another tool's entry already starts it. Run outside an
AppImage (a build folder, the `.deb`), Halo neither updates nor writes one.

`scripts/package.sh` builds a `.deb` against the distribution's own Qt 6 and
`libmpv2` with `cpack` (`dpkg -i` installs it), for local use; releases are
the AppImage. Under WSL set `HALO_MPV_SOFTWARE_GL=1` when there is no GPU.
