# Halo Preview (Qt)

Qt 6 / QML / C++ desktop client, being built to replace the Tauri client in
`apps/desktop`. Today it has the video foundation, the theme, the shared
controls and components, the shell and a gallery page; the app screens
themselves are not built yet, so a normal run still shows the placeholder
player.

## How video is shown

Two top-level windows that always move as one (`platform/window/`):

- The **host** is a plain native window. mpv renders into it with its own
  output (`vo=gpu-next`, Direct3D 11 on Windows), which is what allows HDR
  passthrough, hardware decoding without copies and mpv's own frame timing.
- The **interface** is a frameless, transparent Qt Quick window owned by the
  host and kept exactly over its client area. All UI is drawn there; whatever
  it leaves transparent shows the video.

On Windows the host keeps its native frame (shadow, snapping, resize borders)
but hands the caption area to the app, which draws its own 32 px title bar.
mpv keeps the picture clear of it with `video-margin-ratio-top`
(`player/layout/VideoMargin.h`). On Linux the system title bar stays.

## Layout

Each folder is one library with its own include root, so a library cannot
include what it does not link.

| Path | Target | May use | What |
| --- | --- | --- | --- |
| `core/` | `halo_core` | QtCore, QtNetwork | Everything that is not user interface or a platform call. Today: the `Error` and `Result` types, `art/` (artwork URL rules) |
| `player/` | `halo_player` | QtCore | `mpv/`: `MpvApi` (libmpv loaded at run time), `MpvHandle` (owns the handle), `MpvPlayer`. `layout/`: video placement rules |
| `platform/window/` | `halo_window` | QtCore, QtGui | `WindowPair` and its Windows and generic implementations |
| `app/` | `halo_app`, `halo-preview` | Qt Quick | QML module `Halo.App` (C++ types for QML): `theme/` (palette, `ThemeContext`, the `HaloTheme` attached type, fonts), `icons/` (tinting image provider), `navigation/` (`Navigator`), `art/`, the self-test, `main.cpp` |
| `ui/` | `halo_ui` | QML only | QML module `Halo.Ui`: `controls/` (buttons, fields, menus, dialog, ...), `components/` (art, poster card, medal, shelf, grid, `Breakpoints`), `shell/` (title bar, nav rail, glows), `pages/` (the gallery and, later, the app's pages) |
| `tests/` | `tst_*` | Qt Test | One folder per library |
| `cmake/` | | | `HaloTargets.cmake` (`halo_add_library`, `halo_add_test`), `QtKeychain.cmake` (pinned fetch) |
| `third_party/mpv/include` | | | mpv client API header, tag `v0.42.0` (ISC licence). libmpv itself is not vendored |

Types from the lower libraries reach QML through `app/qml/ForeignTypes.h`;
those libraries do not know QML exists.

## Build and check

Needs Qt 6.8+ (built against 6.10.3), CMake 3.25+, Ninja and git (QtKeychain
is fetched at a pinned commit on the first configure).

**Windows** (Visual Studio with the C++ tools; libmpv is taken from
`apps/desktop/vendor/mpv/libmpv-2.dll` when present, or `-DHALO_MPV_LIBRARY`):

```powershell
scripts\check.ps1            # configure, build, test (release)
scripts\check.ps1 -Debug
$env:PATH = "C:\Qt\6.10.3\msvc2022_64\bin;$env:PATH"
.\build\windows-msvc-release\halo-preview.exe [file-or-url]
```

`HALO_QT_DIR` names the Qt kit when it is not `C:\Qt\6.10.3\msvc2022_64`.

**Linux** (Ubuntu 26.04):

```sh
sudo apt install build-essential cmake ninja-build git pkg-config \
  qt6-base-dev qt6-declarative-dev qt6-declarative-dev-tools \
  qml6-module-qtquick qml6-module-qtquick-window qml6-module-qtqml \
  qml6-module-qtqml-workerscript qml6-module-qtquick-templates \
  libsecret-1-dev libmpv2
scripts/check.sh             # or: scripts/check.sh --debug
./build/linux-gcc-release/halo-preview
```

`HALO_BUILD_DIR` moves the build folder (worth it under WSL, where the source
is on a Windows drive). The app forces the `xcb` platform: embedding mpv in
another window and placing a second window over it both need X11 (XWayland
on a Wayland desktop).

"Checks pass" means the check script exits 0: everything builds with warnings
as errors, the Qt Test suites pass, and `qmllint` reports no warning
(`.qmllint.ini`). The presets in `CMakePresets.json` (`windows-msvc-debug`,
`windows-msvc-release`, `linux-gcc-debug`, `linux-gcc-release`) are what the
scripts use.

Format with `clang-format -i` (`.clang-format`); `.clang-tidy` holds the
project's checkable C++ rules: `clang-tidy -p build/<preset> <file.cpp>`.

With no argument the app plays mpv's generated test pattern. `HALO_LIBMPV`
overrides where libmpv is loaded from; `HALO_MPV_LOG=<file>` writes mpv's
verbose log. Keys: Space, Left/Right (10 s), F, Esc.

## Self-test

```powershell
halo-preview.exe --selftest <output-folder> [--sub <subtitle-file>] [file-or-url]
halo-preview.exe --selftest <output-folder> --pacing <seconds> [file-or-url]
```

The first form plays, pauses, seeks, changes volume and speed, loads the
subtitle, then moves, resizes, maximizes and fullscreens the window pair 50
times, checking after each that the two windows cover the same pixels. It
saves `video.png` (mpv's frame), `interface.png` (the Qt Quick window) and
`selftest.json` (every step, plus mpv's decoder, output and frame counters),
prints one `SELFTEST` line and exits 0 only when nothing failed. The second
form only plays for the given time and fails when more than 0.1% of frames
were dropped or shown late.

The windows move on the real desktop while it runs.

## Gallery

```powershell
halo-preview.exe --gallery [--theme light|dark|system]
halo-preview.exe --gallery --selftest <output-folder>
```

The first form opens the shell with a page showing every control and
component with placeholder data; the choice at the top switches theme. The
second saves pictures of it at content widths 900, 1200 and 1600 in both
themes, the open menus, list and dialog, and the closed navigation pane, and
prints one `SELFTEST` line. The width is the content column's, as the design
measures it. `build/gallery/` is where to put them when comparing with the
Tauri app. The windows move on the real desktop while it runs.

Colours come from `app/theme/Palette.*`, which `tst_app_theme` holds equal
to `apps/desktop/src/styles/tokens.css`; sizes of the controls are held to
the Tauri CSS by `tst_ui_metrics`.
