# Shared by the build scripts: the patched Qt kits Halo builds with on Windows,
# the fingerprint of the patches they were built from, and the compiler setup.

$HaloQtVersion = "6.10.3"
# Written into the kit by build-qt.ps1: "patches <fingerprint>", then
# "config <the kit's Config below>", then the patch names.
$HaloQtMarkerName = "halo-qt-patches.txt"
# The kit for each kind of PC Halo is built for. Static, so Qt is linked into
# the executables. The x64 kit has debug and release, for both of check.ps1's
# builds. ARM64 programs do not run on the x64 PC that builds them, so that
# kit has only the release the installer needs.
$HaloQtKits = @{
    x64   = @{
        Dir         = "C:\Qt\$HaloQtVersion-halotext"
        Config      = "static debug-and-release"
        WorkDirName = "HaloQt"
    }
    arm64 = @{
        Dir         = "C:\Qt\$HaloQtVersion-halotext-arm64"
        Config      = "static release arm64"
        WorkDirName = "HaloQt-arm64"
    }
}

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

# The compiler's environment for programs that run on $Arch, unless this is
# already a developer prompt for it. The compiler itself runs on x64.
function Enter-HaloMsvcEnvironment([ValidateSet("x64", "arm64")][string]$Arch = "x64") {
    if ($env:VSCMD_VER) {
        if ($env:VSCMD_ARG_TGT_ARCH -eq $Arch) { return }
        throw "This prompt builds for $env:VSCMD_ARG_TGT_ARCH, not $Arch. Run the script from a new PowerShell window."
    }
    $component = @{ x64 = "VC.Tools.x86.x64"; arm64 = "VC.Tools.ARM64" }[$Arch]
    $batchFile = @{ x64 = "vcvars64.bat"; arm64 = "vcvarsamd64_arm64.bat" }[$Arch]
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) { throw "Visual Studio was not found (no vswhere.exe)." }
    $install = & $vswhere -latest -products * `
        -requires "Microsoft.VisualStudio.Component.$component" -property installationPath
    if (-not $install) { throw "No Visual Studio with the C++ tools for $Arch was found." }
    $vcvars = Join-Path $install "VC\Auxiliary\Build\$batchFile"
    cmd /c "`"$vcvars`" >nul 2>&1 && set" | ForEach-Object {
        if ($_ -match "^([^=]+)=(.*)$") { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] }
    }
}

# The kind of PC a program or library is built for, from its PE header.
function Get-HaloMachine([string]$Path) {
    $reader = [IO.BinaryReader]::new([IO.File]::OpenRead($Path))
    try {
        $peOffsetField = 0x3C
        $reader.BaseStream.Position = $peOffsetField
        $peOffset = $reader.ReadInt32()
        $signatureLength = 4
        $reader.BaseStream.Position = $peOffset + $signatureLength
        $machine = $reader.ReadUInt16()
    } finally {
        $reader.Dispose()
    }
    switch ($machine) {
        0x8664 { return "x64" }
        0xAA64 { return "arm64" }
        default { return "machine 0x{0:X4}" -f $machine }
    }
}
