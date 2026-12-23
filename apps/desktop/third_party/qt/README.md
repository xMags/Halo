# Halo's Qt patches (Windows)

On Windows, Halo builds and ships Qt 6.10.3 with the patches in `patches/`,
which change how Qt Quick draws text and how a window's picture follows a
resize. `scripts\build-qt.ps1` clones Qt,
applies them and installs the kit (static, debug and release) into
`C:\Qt\6.10.3-halotext`, the kit `scripts\check.ps1` and
`scripts\package.ps1` use by default. The Linux build uses the distribution's
Qt and none of this.

```powershell
scripts\build-qt.ps1    # under an hour on a fast machine; sources and build trees in %LOCALAPPDATA%\HaloQt
```

`scripts\build-qt.ps1 -Arch arm64` builds the same Qt for Windows on ARM into
`C:\Qt\6.10.3-halotext-arm64`, release only. It is cross-compiled with the x64
kit's tools (`moc`, `qsb`, ...), so that kit comes first.

The build writes `halo-qt-patches.txt` into the kit: a fingerprint of the
patches it was built from. `check.ps1` stops when that fingerprint does not
match `patches/`, and warns when a kit has none (an unpatched kit).

## What the patches change

Unpatched, Qt Quick's native text on Windows is heavier than DirectWrite's
own rendering, breaks up at a display scale such as 125% (stray dots, a
doubled row in each letter), and needs workarounds per text item.

- **qtbase `0001-directwrite-grayscale-glyphs`**: grayscale glyphs
  (`Format_A8`) are rendered with DirectWrite's grayscale antialiasing in the
  rendering mode the font face recommends (natural symmetric with grid
  fitting, for `PreferVerticalHinting`), and returned as linear coverage.
  Unpatched, Qt takes the ClearType texture, averages it to gray, and applies
  a fixed `1 - (1 - c)^2.31` boost that thickens every edge whatever the text
  colour.
- **qtdeclarative `0001-grayscale-text-contrast-and-gamma`**: the 8-bit and
  styled text shaders apply DirectWrite's grayscale enhanced contrast and
  gamma alpha correction, which depend on the text colour's brightness, with
  DirectWrite's default parameters (gamma 1.8, grayscale enhanced contrast
  1.0). The formula follows `dwrite.hlsl` in Microsoft's Windows Terminal
  (MIT licence).
- **qtdeclarative `0002-grayscale-text-by-default-on-windows`**: native text
  that asks for no particular antialiasing (text fields, `TextEdit`, plain
  `Text`) takes the grayscale path above instead of the uncorrected ClearType
  one.
- **qtdeclarative `0003-styled-text-margins-in-device-pixels`**: a Qt bug fix.
  Styled text (`Text.Raised`, `Sunken`, `Outline`) grew each glyph quad by
  its margin in logical pixels but its texture coordinates by the same number
  of texels, so at a device pixel ratio other than 1 every glyph was
  stretched and nearest sampling doubled one of its rows.
- **qtbase `0002-d3d11-live-resize`** prepares the new client area during
  `WM_NCCALCSIZE` while the user resizes the window. Halo measures the custom
  title bar and publishes the physical size first. Qt then draws that size
  before Windows moves the frame. `WM_SIZE` still reconciles the actual size.
  If the desktop compositor samples between the two updates, DXGI scales the
  last complete frame to cover the client. The swapchain uses the native
  client size so fractional display scales leave no resampling at rest.
- **qtdeclarative `0004-d3d11-resize-with-scene-sync`** keeps a render-thread
  animation (for example the gallery spinner) from resizing the buffers while
  it still has the old layout. The next synchronized frame does both together.

The text shaders' gamma and contrast are fixed at DirectWrite's defaults, so
a display tuned with Windows' ClearType settings does not change them.

## Updating Qt

Change `$HaloQtVersion` in `scripts\QtKit.ps1`, check that every patch still
applies (`build-qt.ps1` stops on one that does not), refresh the ones that
moved, and run the checks. Drop a patch once Qt ships the same change.

## Licence

Qt is used under the LGPL/GPL and linked statically into Halo, which is
GPL-3.0: Halo's source and these patches are the source of what the installer
ships, the patched Qt included.
