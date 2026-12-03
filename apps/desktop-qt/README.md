# Halo Qt (prototype)

Qt 6 / QML / C++ desktop client, started as a spike to prove the hard part of
a cross-platform rewrite: libmpv video and a QML overlay in one scene, with
no second window.

## What it does today

- `MpvApi` loads libmpv at run time (`HALO_LIBMPV` overrides the path).
- `MpvHandle` owns the `mpv_handle`, shared by the player (GUI thread) and the
  renderer (render thread) so teardown order is safe.
- `MpvPlayer` exposes position, duration, pause, buffering, volume and the
  active hardware decoder to QML.
- `MpvVideoItem` (`MpvVideo` in QML) renders through libmpv's OpenGL render API
  into a `QQuickFramebufferObject`. The scene graph is forced onto OpenGL in
  `main.cpp`.
- `qml/Main.qml` draws the controls over the video: seek bar, pause, time,
  scrims, auto-hide. Keys: Space, Left/Right (10 s), F, Esc.

## Build (Windows, MSVC)

Needs Qt 6.8+ (built against 6.10.3 `msvc2022_64`), CMake, Ninja, and a libmpv
shared library (the repo's `apps/desktop/vendor/mpv/libmpv-2.dll` works).

```powershell
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=C:/Qt/6.10.3/msvc2022_64 `
  -DHALO_MPV_LIBRARY="C:/path/to/libmpv-2.dll"
cmake --build build
$env:PATH = "C:\Qt\6.10.3\msvc2022_64\bin;$env:PATH"
.\build\halo-qt.exe [file-or-url]
```

With no argument it plays mpv's generated test pattern.

`--selftest <png>` grabs a frame after playback starts, prints one result line
and exits (0 = visible video captured). `HALO_MPV_LOG=<file>` writes mpv's
verbose log.

## Third-party

`third_party/mpv/include/mpv/*.h` are mpv's public client API headers from tag
`v0.42.0` (ISC licence), fetched from github.com/mpv-player/mpv. libmpv itself
is not vendored here.

## Build (Linux, Ubuntu 26.04)

```sh
sudo apt install build-essential cmake ninja-build qt6-base-dev \
  qt6-declarative-dev qt6-declarative-dev-tools libqt6opengl6-dev \
  qml6-module-qtquick qml6-module-qtquick-window qml6-module-qtqml \
  qml6-module-qtqml-workerscript qml6-module-qtquick-templates libmpv2
cmake -S . -B build -G Ninja && cmake --build build
QT_QPA_PLATFORM=xcb ./build/halo-qt
```

## Known issue

Under WSL2 (WSLg), the video is black in roughly half to two thirds of runs
while the QML overlay and playback clock work. mpv reports normal frames, and
the framebuffer it renders into is black. It is not tied to the Qt platform
(xcb or wayland), render loop, software or GPU Mesa driver, hwdec, mpv options
or GL state; the cause is not found. Windows produced a visible frame in every
run tried. Check on a real Linux desktop before drawing conclusions.
