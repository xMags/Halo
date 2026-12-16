# Builds the Linux release (an AppImage with Velopack's update packages) in
# Docker, from Windows: Docker Desktop's Linux engine runs the build image in
# packaging\linux. It publishes nothing.
#   scripts\package-appimage.ps1              check, then package
#   scripts\package-appimage.ps1 -NoCheck     package without the checks
# build\package-linux\releases holds what a GitHub release of the app carries
# for Linux. The first run builds Qt and libmpv into the image (most of an
# hour); later runs reuse it, and the build tree is kept in the Docker volume
# halo-linux-build.
param([switch]$NoCheck)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$repo = Resolve-Path (Join-Path $root "..\..")
$image = "halo-linux-build:dev"
$out = Join-Path $root "build\package-linux"

if (-not (Get-Command docker -ErrorAction SilentlyContinue)) {
    throw "Packaging for Linux needs Docker Desktop: https://www.docker.com/products/docker-desktop/"
}
docker build -t $image (Join-Path $root "packaging\linux")
if ($LASTEXITCODE -ne 0) { throw "The build image did not build." }

New-Item -ItemType Directory -Force $out | Out-Null
$arguments = @()
if ($NoCheck) { $arguments += "--no-check" }
docker run --rm `
    -v "${repo}:/src:ro" `
    -v "halo-linux-build:/build" `
    -v "${out}:/out" `
    $image bash /src/apps/desktop/packaging/linux/package.sh @arguments
if ($LASTEXITCODE -ne 0) { throw "The Linux release was not built." }
Write-Host "Linux release files: $(Join-Path $out 'releases')"
