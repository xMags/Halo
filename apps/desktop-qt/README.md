# Halo Preview (Qt)

Qt 6 / QML / C++ desktop client, being built to replace the Tauri client in
`apps/desktop`. Today it is the video foundation only: it plays a file or URL
with placeholder controls.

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

| Path | What |
| --- | --- |
| `app/` | `main.cpp` wiring, and the self-test |
| `player/mpv/` | `MpvApi` (libmpv loaded at run time), `MpvHandle` (owns the handle), `MpvPlayer` (what QML sees) |
| `player/layout/` | Video placement rules |
| `platform/window/` | `WindowPair` and its Windows and generic implementations |
| `ui/` | QML (`Halo.Ui` module) |
| `third_party/mpv/include` | mpv client API header, tag `v0.42.0` (ISC licence). libmpv itself is not vendored |

## Build (Windows, MSVC)

Needs Qt 6.8+ (built against 6.10.3 `msvc2022_64`), CMake, Ninja, and a libmpv
shared library (the repo's `apps/desktop/vendor/mpv/libmpv-2.dll` works). Run
from a Visual Studio developer prompt (`vcvars64.bat`).

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo `
  -DCMAKE_PREFIX_PATH=C:/Qt/6.10.3/msvc2022_64 `
  -DHALO_MPV_LIBRARY="C:/path/to/libmpv-2.dll"
cmake --build build
$env:PATH = "C:\Qt\6.10.3\msvc2022_64\bin;$env:PATH"
.\build\halo-preview.exe [file-or-url]
```

With no argument it plays mpv's generated test pattern. `HALO_LIBMPV` overrides
where libmpv is loaded from; `HALO_MPV_LOG=<file>` writes mpv's verbose log.
Keys: Space, Left/Right (10 s), F, Esc.

## Self-test

```powershell
.\build\halo-preview.exe --selftest <output-folder> [--sub <subtitle-file>] [file-or-url]
.\build\halo-preview.exe --selftest <output-folder> --pacing <seconds> [file-or-url]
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

## Build (Linux, Ubuntu 26.04)

```sh
sudo apt install build-essential cmake ninja-build qt6-base-dev \
  qt6-declarative-dev qt6-declarative-dev-tools \
  qml6-module-qtquick qml6-module-qtquick-window qml6-module-qtqml \
  qml6-module-qtqml-workerscript qml6-module-qtquick-templates libmpv2
cmake -S . -B build -G Ninja && cmake --build build
./build/halo-preview
```

The app forces the `xcb` platform: embedding mpv in another window and
placing a second window over it both need X11 (XWayland on a Wayland desktop).
