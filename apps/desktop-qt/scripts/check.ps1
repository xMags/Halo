# Configures, builds and tests the app. "Checks pass" means this exits 0.
#   scripts\check.ps1            release build
#   scripts\check.ps1 -Debug     debug build
# HALO_QT_DIR names the Qt kit (default C:\Qt\6.10.3\msvc2022_64).
param([switch]$Debug)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$preset = if ($Debug) { "windows-msvc-debug" } else { "windows-msvc-release" }

if (-not $env:HALO_QT_DIR) { $env:HALO_QT_DIR = "C:\Qt\6.10.3\msvc2022_64" }
if (-not (Test-Path "$env:HALO_QT_DIR\bin\qmake.exe")) {
    throw "No Qt kit at $env:HALO_QT_DIR. Set HALO_QT_DIR to the msvc2022_64 folder."
}

# The compiler's environment, unless this is already a developer prompt.
if (-not $env:VSCMD_VER) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) { throw "Visual Studio was not found (no vswhere.exe)." }
    $install = & $vswhere -latest -products * `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $install) { throw "No Visual Studio with the C++ tools was found." }
    $vcvars = Join-Path $install "VC\Auxiliary\Build\vcvars64.bat"
    cmd /c "`"$vcvars`" >nul 2>&1 && set" | ForEach-Object {
        if ($_ -match "^([^=]+)=(.*)$") { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] }
    }
}

Push-Location $root
try {
    cmake --preset $preset
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    # Keep going past a failed target, so one locked or broken target still
    # leaves every test that did build to run.
    cmake --build --preset $preset -- -k 0
    $built = $LASTEXITCODE
    $build = Join-Path $root "build\$preset"
    $running = Get-Process -Name halo-preview -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -and $_.Path.StartsWith($build, [StringComparison]::OrdinalIgnoreCase) }
    ctest --preset $preset
    $tested = $LASTEXITCODE
    if ($built -ne 0) {
        if ($running) {
            Write-Host "halo-preview.exe was not relinked: Halo Preview is running from this build (process $($running.Id -join ', ')). Close it and run the checks again." -ForegroundColor Red
        }
        Write-Host "The build failed: the tests above ran on what did build." -ForegroundColor Red
        exit $built
    }
    exit $tested
} finally {
    Pop-Location
}
