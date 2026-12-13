# Configures, builds and tests the app. "Checks pass" means this exits 0.
#   scripts\check.ps1            release build
#   scripts\check.ps1 -Debug     debug build
# HALO_QT_DIR names the Qt kit (default C:\Qt\6.10.3-halotext, the patched
# kit scripts\build-qt.ps1 builds).
param([switch]$Debug)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$preset = if ($Debug) { "windows-msvc-debug" } else { "windows-msvc-release" }
. (Join-Path $PSScriptRoot "QtKit.ps1")

if (-not $env:HALO_QT_DIR) { $env:HALO_QT_DIR = $HaloQtDefaultDir }
if (-not (Test-Path "$env:HALO_QT_DIR\bin\qmake.exe")) {
    throw "No Qt kit at $env:HALO_QT_DIR. Build it with scripts\build-qt.ps1, or set HALO_QT_DIR to another kit's msvc2022_64 folder."
}
# The kit's text rendering comes from third_party\qt\patches: a kit built
# from other patches would test something else than the installer ships.
$marker = Join-Path $env:HALO_QT_DIR $HaloQtMarkerName
if (Test-Path $marker) {
    if ((Get-Content $marker -TotalCount 1) -ne "patches $(Get-HaloQtPatchFingerprint)") {
        throw "The Qt kit at $env:HALO_QT_DIR was built from other patches than third_party\qt\patches. Run scripts\build-qt.ps1."
    }
} else {
    Write-Warning "$env:HALO_QT_DIR is not built from third_party\qt\patches: text will not render as it does in Halo's builds."
}

Enter-HaloMsvcEnvironment

Push-Location $root
try {
    # CMake keeps what it found of Qt in the cache: after a change of kit (its
    # folder, or a kit rebuilt in place, shared to static), configure from
    # scratch or the build stays on the old one.
    $kit = "$env:HALO_QT_DIR`n" + $(if (Test-Path $marker) { (Get-Content $marker -Raw).Trim() } else { "unpatched" })
    $kitFile = Join-Path $root "build\$preset\halo-qt-kit.txt"
    $fresh = @()
    if ((Test-Path (Join-Path $root "build\$preset\CMakeCache.txt")) -and
        (-not (Test-Path $kitFile) -or (Get-Content $kitFile -Raw).Trim() -ne $kit.Trim())) {
        Write-Host "The Qt kit changed; configuring $preset from scratch."
        $fresh = @("--fresh")
    }
    cmake --preset $preset @fresh
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Set-Content -Path $kitFile -Value $kit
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
