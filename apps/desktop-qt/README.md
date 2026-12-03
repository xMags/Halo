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
