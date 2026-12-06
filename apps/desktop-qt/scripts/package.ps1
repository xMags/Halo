# Builds the Windows installer: checks the build, installs it into a staging
# folder and runs makensis over it. The installer lands in build\package.
#   scripts\package.ps1
# NSIS is taken from NSIS_DIR, else from the folder the Tauri toolchain
# keeps it in (%LOCALAPPDATA%\tauri\NSIS).
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$nsis = if ($env:NSIS_DIR) { $env:NSIS_DIR } else { Join-Path $env:LOCALAPPDATA "tauri\NSIS" }
$makensis = Join-Path $nsis "makensis.exe"
if (-not (Test-Path $makensis)) { throw "makensis.exe was not found in $nsis. Set NSIS_DIR." }

& (Join-Path $PSScriptRoot "check.ps1")
if ($LASTEXITCODE -ne 0) { throw "The checks failed; no installer was built." }

$build = Join-Path $root "build\windows-msvc-release"
$stage = Join-Path $root "build\package\stage"
$out = Join-Path $root "build\package"
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory -Force $out | Out-Null
cmake --install $build --prefix $stage
if ($LASTEXITCODE -ne 0) { throw "cmake --install failed." }
# The app loads libmpv only from beside its executable: an installer without
# it would install an app that plays nothing.
if (-not (Test-Path (Join-Path $stage "bin\libmpv-2.dll"))) {
    throw "libmpv-2.dll is not in the installed folder. Set HALO_MPV_LIBRARY when configuring; no installer was built."
}

$version = (Select-String -Path (Join-Path $root "CMakeLists.txt") -Pattern 'project\(HaloPreview VERSION ([0-9.]+)').Matches[0].Groups[1].Value
$setup = Join-Path $out "HaloPreview-$version-setup.exe"
& $makensis /V2 "/DSOURCE_DIR=$stage" "/DVERSION=$version" "/DOUT_FILE=$setup" "/DICON_FILE=$(Join-Path $root 'assets\icons\halo.ico')" (Join-Path $root "packaging\windows\halo-preview.nsi")
if ($LASTEXITCODE -ne 0) { throw "makensis failed." }
Write-Host "Built $setup"
