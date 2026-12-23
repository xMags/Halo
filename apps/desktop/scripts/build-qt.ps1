# Builds the Qt kit Halo uses on Windows: Qt 6.10.3 with the patches in
# third_party\qt\patches, static, debug and release, installed into
# C:\Qt\6.10.3-halotext. See third_party\qt\README.md for what the patches
# change.
#   scripts\build-qt.ps1
#   scripts\build-qt.ps1 -Arch arm64     the release-only kit for Windows on ARM
#   scripts\build-qt.ps1 -Prefix D:\Qt\halo -WorkDir D:\qt-work
# The ARM64 kit is built on an x64 PC with the x64 kit's tools (moc, qsb, ...),
# so build the x64 kit first.
# The Qt sources and build trees go in WorkDir (tens of GB). A module whose
# patches have not changed since it was installed is not rebuilt. A kit this
# script built with another configuration is removed and built again.
param(
    [ValidateSet("x64", "arm64")][string]$Arch = "x64",
    [string]$Prefix = "",
    [string]$WorkDir = ""
)

$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "QtKit.ps1")
$kit = $HaloQtKits[$Arch]
$config = $kit.Config
if (-not $Prefix) { $Prefix = $kit.Dir }
if (-not $WorkDir) { $WorkDir = Join-Path $env:LOCALAPPDATA $kit.WorkDirName }

# In build order. Halo links Core, Gui, Network, Qml, Quick, QuickControls2,
# Svg and Test, imports Quick's Dialogs, Effects, Layouts, Shapes and
# Templates, deploys the image format plugins and runs lupdate/lrelease.
$modules = @("qtbase", "qtshadertools", "qtdeclarative", "qtsvg", "qtimageformats", "qttools")
$patchDir = Get-HaloQtPatchDir
$fingerprint = Get-HaloQtPatchFingerprint
$tag = "v$HaloQtVersion"

# What qtbase is configured with; the other modules take it from qtbase.
$archOptions = @("-debug-and-release")
if ($Arch -eq "arm64") {
    $hostKit = $HaloQtKits.x64.Dir
    $hostMarker = Join-Path $hostKit $HaloQtMarkerName
    if (-not (Test-Path $hostMarker) -or (Get-Content $hostMarker -TotalCount 1) -ne "patches $fingerprint") {
        throw "The ARM64 kit needs the tools of a current x64 kit in $hostKit. Run scripts\build-qt.ps1 first."
    }
    $archOptions = @("-release", "-platform", "win32-arm64-msvc", "-qt-host-path", $hostKit)
}

Enter-HaloMsvcEnvironment $Arch

$running = Get-Process -ErrorAction SilentlyContinue |
    Where-Object { $_.Path -and $_.Path.StartsWith($Prefix, [StringComparison]::OrdinalIgnoreCase) }
if ($running) {
    throw "Programs are running from $Prefix ($($running.Name -join ', ')); its libraries cannot be replaced. Close them first."
}

# A kit of another configuration (or the shared kit this script used to
# build) is replaced whole: installing over it would leave its libraries
# behind. Only a kit with this script's marker is ever removed.
if ((Test-Path $Prefix) -and (Get-ChildItem -Force $Prefix | Select-Object -First 1)) {
    $marker = Join-Path $Prefix $HaloQtMarkerName
    if (-not (Test-Path $marker)) {
        throw "$Prefix is not a kit this script built (no $HaloQtMarkerName). Remove it or choose another -Prefix."
    }
    if (@(Get-Content $marker -TotalCount 2)[1] -ne "config $config") {
        Write-Host "Removing the kit in $Prefix, which was built with another configuration"
        Remove-Item -Recurse -Force $Prefix
        foreach ($dir in "build", "done") {
            Remove-Item -Recurse -Force -ErrorAction SilentlyContinue (Join-Path $WorkDir $dir)
        }
    }
}

foreach ($dir in "src", "build", "logs", "done") {
    New-Item -ItemType Directory -Force (Join-Path $WorkDir $dir) | Out-Null
}

function Invoke-Logged([string]$log, [scriptblock]$block) {
    & $block *>> $log
    if ($LASTEXITCODE -ne 0) { throw "Failed (exit $LASTEXITCODE); see $log" }
}

# Keeps a module's licence and notice files in the kit, in their own folders,
# for the installer to carry (as packaging\linux\build-qt.sh does).
function Copy-QtLicenses([string]$module) {
    $src = Join-Path $WorkDir "src\$module"
    $files = Get-ChildItem -Path $src -Recurse -File |
        Where-Object {
            $_.FullName -notmatch "\\(tests|examples)\\" -and
            ($_.Name -match "^(LICEN[CS]E|COPYING|NOTICE)" -or $_.Directory.Name -eq "LICENSES" -or
             $_.Name -in "Copyright", "qt_attribution.json")
        }
    if (-not $files) { throw "No licence files found in $src" }

    foreach ($file in $files) {
        $relative = [IO.Path]::GetRelativePath($src, $file.FullName)
        $target = Join-Path $Prefix "licenses\$module\$relative"
        New-Item -ItemType Directory -Force (Split-Path -Parent $target) | Out-Null
        Copy-Item -Force $file.FullName $target
    }
}

foreach ($m in $modules) {
    $src = Join-Path $WorkDir "src\$m"
    $bld = Join-Path $WorkDir "build\$m"
    $log = Join-Path $WorkDir "logs\$m.log"
    $stamp = Join-Path $WorkDir "done\$m"
    $patches = @(Get-ChildItem -Path (Join-Path $patchDir $m) -Filter *.patch -File -ErrorAction SilentlyContinue |
        Sort-Object Name)
    # A module is current when it was installed into this prefix from these patches.
    $want = "$Prefix $fingerprint $config"
    if ((Test-Path $stamp) -and (Get-Content $stamp -Raw).Trim() -eq $want) {
        Write-Host "$m is up to date"
        continue
    }
    Remove-Item -Force -ErrorAction SilentlyContinue $log
    $start = Get-Date

    if (-not (Test-Path $src)) {
        Write-Host "$m : cloning $tag"
        # LF line endings, as in Qt's repository and in the patches.
        Invoke-Logged $log { git -c core.autocrlf=false clone --quiet --depth 1 --branch $tag `
            "https://code.qt.io/qt/$m.git" $src }
    }
    if ($patches.Count -gt 0) {
        # From the pristine tag every time, so an edited patch never lands on
        # top of its older version.
        Invoke-Logged $log { git -C $src reset --quiet --hard }
        Invoke-Logged $log { git -C $src clean --quiet -fd }
        foreach ($p in $patches) {
            Write-Host "$m : applying $($p.Name)"
            Invoke-Logged $log { git -C $src apply --whitespace=nowarn $p.FullName }
        }
    }

    New-Item -ItemType Directory -Force $bld | Out-Null
    Push-Location $bld
    try {
        if (-not (Test-Path "CMakeCache.txt")) {
            Write-Host "$m : configuring"
            if ($m -eq "qtbase") {
                Invoke-Logged $log { & "$src\configure.bat" -prefix $Prefix -static @archOptions `
                    -opensource -confirm-license -nomake examples -nomake tests }
            } elseif ($m -eq "qttools") {
                # Only lupdate and lrelease, which Halo's build runs.
                Invoke-Logged $log { & "$Prefix\bin\qt-configure-module.bat" $src -- `
                    -DFEATURE_assistant=OFF -DFEATURE_designer=OFF -DFEATURE_distancefieldgenerator=OFF `
                    -DFEATURE_pixeltool=OFF -DFEATURE_qdoc=OFF -DFEATURE_clang=OFF -DFEATURE_qtdiag=OFF `
                    -DFEATURE_qtplugininfo=OFF -DFEATURE_qdbus=OFF }
            } else {
                Invoke-Logged $log { & "$Prefix\bin\qt-configure-module.bat" $src }
            }
        }
        Write-Host "$m : building"
        Invoke-Logged $log { cmake --build . --parallel }
        Write-Host "$m : installing"
        Invoke-Logged $log { cmake --install . }
    } finally {
        Pop-Location
    }
    Set-Content -Path $stamp -Value $want -NoNewline
    Write-Host ("$m : done in {0:N0} min" -f ((Get-Date) - $start).TotalMinutes)
}

# The build's own tools (qttools) are not shipped.
$modules | Where-Object { $_ -ne "qttools" } | ForEach-Object { Copy-QtLicenses $_ }

# check.ps1 reads this to tell a current kit from a stale or unpatched one.
$lines = @("patches $fingerprint", "config $config") + (Get-ChildItem -Path $patchDir -Recurse -File -Filter *.patch |
    Sort-Object { $_.Directory.Name }, Name | ForEach-Object { "$($_.Directory.Name)/$($_.Name)" })
Set-Content -Path (Join-Path $Prefix $HaloQtMarkerName) -Value $lines
Write-Host "Qt $HaloQtVersion ($config) with Halo's patches is installed in $Prefix"
