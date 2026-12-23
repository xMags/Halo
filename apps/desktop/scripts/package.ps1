# Builds the Windows release with Velopack: checks the build, installs it into
# a staging folder and packs that. It publishes nothing.
#   scripts\package.ps1             a delta from the newest published release too
#   scripts\package.ps1 -NoDelta    full packages only (no network)
# build\package\releases holds what a GitHub release of the app carries:
# Halo-win-Setup.exe, the full (and delta) package, releases.win.json and a
# portable zip. build\package\Halo_<version>_x64-setup.exe is the installer
# under the name the product site links.
# Needs the .NET SDK (8 or newer) for Velopack's vpk tool, which is installed
# at the library's version into build\tools on first use.
param([switch]$NoDelta)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$repository = "https://github.com/xMags/Halo"

# vpk at the version of the Velopack library the app links: they must match.
$velopack = (Select-String -Path (Join-Path $root "cmake\Velopack.cmake") `
    -Pattern 'set\(HALO_VELOPACK_VERSION "([0-9.]+)"\)').Matches[0].Groups[1].Value
$tools = Join-Path $root "build\tools\vpk-$velopack"
$vpk = Join-Path $tools "vpk.exe"
if (-not (Test-Path $vpk)) {
    if (-not (Get-Command dotnet -ErrorAction SilentlyContinue)) {
        throw "Packaging needs the .NET SDK (8 or newer) for Velopack's vpk tool: https://dotnet.microsoft.com/download"
    }
    dotnet tool install vpk --version $velopack --tool-path $tools
    if ($LASTEXITCODE -ne 0) { throw "Installing vpk $velopack failed." }
}

& (Join-Path $PSScriptRoot "check.ps1")
if ($LASTEXITCODE -ne 0) { throw "The checks failed; no release was built." }

$build = Join-Path $root "build\windows-msvc-release"
$out = Join-Path $root "build\package"
$stage = Join-Path $out "stage"
$releases = Join-Path $out "releases"
foreach ($dir in $stage, $releases) {
    if (Test-Path $dir) { Remove-Item -Recurse -Force $dir }
}
New-Item -ItemType Directory -Force $releases | Out-Null
cmake --install $build --prefix $stage
if ($LASTEXITCODE -ne 0) { throw "cmake --install failed." }
# The app loads libmpv only from beside its executable: a release without it
# would install an app that plays nothing.
if (-not (Test-Path (Join-Path $stage "bin\libmpv-2.dll"))) {
    throw "libmpv-2.dll is not in the installed folder. Set HALO_MPV_LIBRARY when configuring; no release was built."
}

# So must the licences of everything in it (packaging\licenses\NOTICE.txt).
foreach ($license in "halo\LICENSE", "halo\NOTICE.txt", "libmpv\mpv.txt", "qt\qtbase\LICENSES") {
    if (-not (Test-Path (Join-Path $stage "bin\licenses\$license"))) {
        throw "licenses\$license is not in the installed folder. Qt's come with the kit: run scripts\build-qt.ps1 again. No release was built."
    }
}

$version = (Select-String -Path (Join-Path $root "CMakeLists.txt") -Pattern 'project\(Halo VERSION ([0-9.]+)').Matches[0].Groups[1].Value

# A delta is made against the newest published release, when there is one.
if (-not $NoDelta) {
    & $vpk download github --repoUrl $repository --outputDir $releases
    if ($LASTEXITCODE -ne 0) {
        Write-Warning "No earlier release could be downloaded; this one has no delta package."
    }
}

& $vpk pack --packId Halo --packVersion $version --packTitle Halo --packAuthors "Last Projects" `
    --runtime win-x64 `
    --packDir (Join-Path $stage "bin") --mainExe HaloPlayer.exe `
    --icon (Join-Path $root "assets\icons\halo.ico") --shortcuts Desktop,StartMenuRoot `
    --outputDir $releases
if ($LASTEXITCODE -ne 0) { throw "vpk pack failed." }

$setup = Join-Path $out "Halo_${version}_x64-setup.exe"
Copy-Item (Join-Path $releases "Halo-win-Setup.exe") $setup -Force
Write-Host "Built Halo $version"
Write-Host "  installer: $setup"
Write-Host "  release files: $releases"
