# Builds the Windows release with Velopack: checks the build, installs it into
# a staging folder and packs that. It publishes nothing.
#   scripts\package.ps1             a delta from the newest published release too
#   scripts\package.ps1 -NoDelta    full packages only (no network)
#   scripts\package.ps1 -Arch arm64 the release for Windows on ARM
# build\package\releases holds what a GitHub release of the app carries:
# Halo-win-Setup.exe, the full (and delta) package, releases.win.json and a
# portable zip. build\package\Halo_<version>_x64-setup.exe is the installer
# under the name the product site links. The ARM64 release is in
# build\package-arm64 and has an update channel of its own (win-arm64), so an
# installed app is only ever offered builds for its own kind of PC.
# Needs the .NET SDK (8 or newer) for Velopack's vpk tool, which is installed
# at the library's version into build\tools on first use.
param(
    [switch]$NoDelta,
    [ValidateSet("x64", "arm64")][string]$Arch = "x64"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$target = @{
    x64   = @{ Preset = "windows-msvc-release"; Folder = "package"; Channel = "win" }
    arm64 = @{ Preset = "windows-msvc-arm64-release"; Folder = "package-arm64"; Channel = "win-arm64" }
}[$Arch]
$repository = "https://github.com/xMags/Halo"
. (Join-Path $PSScriptRoot "QtKit.ps1")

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

$check = Join-Path $PSScriptRoot "check.ps1"
if ($Arch -eq "arm64") {
    # The tests run on x64 only. In a process of their own: this one is about
    # to be set up for the ARM64 compiler and kit.
    & (Get-Process -Id $PID).Path -NoProfile -File $check
    if ($LASTEXITCODE -ne 0) { throw "The x64 checks failed; no release was built." }
}
& $check -Arch $Arch
if ($LASTEXITCODE -ne 0) { throw "The checks failed; no release was built." }

$build = Join-Path $root "build\$($target.Preset)"
$out = Join-Path $root "build\$($target.Folder)"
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

# Nor may a file for another kind of PC get in, which only a user would notice.
# Microsoft's ARM64 runtime has one library marked x64, there for x64 code in
# ARM64 programs. Nothing in Halo loads it.
$markedX64OnArm = "vcruntime140_1.dll"
foreach ($file in Get-ChildItem (Join-Path $stage "bin\*") -Include *.exe, *.dll) {
    if ($Arch -eq "arm64" -and $file.Name -eq $markedX64OnArm) { continue }

    $machine = Get-HaloMachine $file.FullName
    if ($machine -ne $Arch) { throw "$($file.Name) is built for $machine, not $Arch. No release was built." }
}
if ($Arch -eq "arm64" -and -not (Test-Path (Join-Path $stage "bin\vulkan-1.dll"))) {
    throw "vulkan-1.dll is not in the installed folder (see vendor\README.md). No release was built."
}

$version = (Select-String -Path (Join-Path $root "CMakeLists.txt") -Pattern 'project\(Halo VERSION ([0-9.]+)').Matches[0].Groups[1].Value

# A delta is made against the newest published release, when there is one.
if (-not $NoDelta) {
    & $vpk download github --repoUrl $repository --channel $target.Channel --outputDir $releases
    if ($LASTEXITCODE -ne 0) {
        Write-Warning "No earlier release could be downloaded; this one has no delta package."
    }
}

& $vpk pack --packId Halo --packVersion $version --packTitle Halo --packAuthors "Last Projects" `
    --runtime "win-$Arch" --channel $target.Channel `
    --packDir (Join-Path $stage "bin") --mainExe HaloPlayer.exe `
    --icon (Join-Path $root "assets\icons\halo.ico") --shortcuts Desktop,StartMenuRoot `
    --outputDir $releases
if ($LASTEXITCODE -ne 0) { throw "vpk pack failed." }

$setup = Join-Path $out "Halo_${version}_${Arch}-setup.exe"
Copy-Item (Join-Path $releases "Halo-$($target.Channel)-Setup.exe") $setup -Force
Write-Host "Built Halo $version"
Write-Host "  installer: $setup"
Write-Host "  release files: $releases"
