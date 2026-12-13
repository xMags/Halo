# Shared by build-qt.ps1 and check.ps1: the patched Qt kit Halo builds with
# on Windows, and the fingerprint of the patches it was built from.

$HaloQtVersion = "6.10.3"
$HaloQtDefaultDir = "C:\Qt\$HaloQtVersion-halotext"
# Written into the kit by build-qt.ps1: "patches <fingerprint>", then
# "config <HaloQtConfig>", then the patch names.
$HaloQtMarkerName = "halo-qt-patches.txt"
# Static, so Qt is linked into the executables; debug and release, for both
# of check.ps1's builds.
$HaloQtConfig = "static debug-and-release"

function Get-HaloQtPatchDir {
    return Join-Path (Split-Path -Parent $PSScriptRoot) "third_party\qt\patches"
}

# One SHA-256 over every patch's module, name and contents, so any added,
# removed or edited patch changes it.
function Get-HaloQtPatchFingerprint {
    $dir = Get-HaloQtPatchDir
    $lines = Get-ChildItem -Path $dir -Recurse -File -Filter *.patch |
        Sort-Object { $_.Directory.Name }, Name |
        ForEach-Object {
            "$($_.Directory.Name)/$($_.Name) $((Get-FileHash -Algorithm SHA256 $_.FullName).Hash)"
        }
    $bytes = [Text.Encoding]::UTF8.GetBytes(($lines -join "`n"))
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        return ([BitConverter]::ToString($sha.ComputeHash($bytes)) -replace "-", "").ToLowerInvariant()
    } finally {
        $sha.Dispose()
    }
}

# The compiler's environment, unless this is already a developer prompt.
function Enter-HaloMsvcEnvironment {
    if ($env:VSCMD_VER) { return }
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
