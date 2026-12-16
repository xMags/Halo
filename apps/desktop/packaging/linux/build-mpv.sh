#!/usr/bin/env bash
# Builds the libmpv the Linux release ships (libmpv.so.2) with the libraries
# it needs that 22.04 has too old or not at all: dav1d, FFmpeg, libass and
# libplacebo. GPL, as the Windows release's libmpv is. Run inside the build
# image (Dockerfile).
#   build-mpv.sh <prefix>
set -euo pipefail

prefix="$1"
work=/tmp/mpv-work
jobs="$(nproc)"
export PKG_CONFIG_PATH="$prefix/lib/pkgconfig"
export LD_LIBRARY_PATH="$prefix/lib"

# Clones a tag and checks it is the commit it named when it was pinned.
fetch() {
    local name="$1" url="$2" tag="$3" commit="$4"
    git clone --quiet --depth 1 --recurse-submodules --shallow-submodules --branch "$tag" "$url" "$work/$name"
    local actual
    actual="$(git -C "$work/$name" rev-parse HEAD)"
    if [[ "$actual" != "$commit" ]]; then
        echo "$name $tag is at $actual, not the pinned $commit" >&2
        exit 1
    fi
    collect_licenses "$work/$name" "$prefix/share/licenses/$name"
}

# Keeps a source tree's licence and notice files under <dest>, in their own
# folders, for the AppImage to carry (the sources are deleted after the
# build). Generous on purpose: a third-party folder that is not compiled in
# costs a few kilobytes.
collect_licenses() {
    local src="$1" dest="$2"
    mkdir -p "$dest"
    (cd "$src" && find . \( -name .git -o -name tests -o -name examples \) -prune -o -type f \
        \( -iname 'LICENSE*' -o -iname 'LICENCE*' -o -iname 'COPYING*' -o -iname 'NOTICE*' \
        -o -name Copyright -o -name qt_attribution.json -o -path './LICENSES/*' \) -print0) |
        while IFS= read -r -d '' file; do
            mkdir -p "$dest/$(dirname "$file")"
            cp "$src/$file" "$dest/$file"
        done
}

meson_build() {
    local name="$1"
    shift
    meson setup "$work/$name/build" "$work/$name" --prefix "$prefix" --libdir lib \
        --buildtype release "$@"
    ninja -C "$work/$name/build" install
}

mkdir -p "$work"

fetch dav1d https://code.videolan.org/videolan/dav1d.git 1.5.5 6c7bee685677fd997a431302be4fea8ea4017606
meson_build dav1d -Denable_tools=false -Denable_tests=false

fetch ffmpeg https://github.com/FFmpeg/FFmpeg.git n9.0.3 76c070aa057b590b75343e848f8b98b03c496572
(
    cd "$work/ffmpeg"
    # OpenSSL (for https streams) is 22.04's OpenSSL 3, which the AppImage
    # carries: newer distributions ship only OpenSSL 4 (libssl.so.4, Fedora
    # 45 and Arch), so the system's cannot stand in. Its fixes arrive with a
    # rebuilt image, which takes 22.04's latest. Its Apache licence needs GPL
    # version 3.
    # Of the devices only lavfi, the generated sources the player's tests
    # play (av://lavfi:anullsrc); capture devices are not wanted.
    ./configure --prefix="$prefix" --enable-shared --disable-static \
        --disable-programs --disable-doc --disable-debug \
        --disable-indevs --disable-outdevs --enable-indev=lavfi \
        --enable-gpl --enable-version3 --enable-openssl \
        --enable-libdav1d --enable-vaapi --enable-vdpau --enable-libdrm
    make -j"$jobs"
    make install
)

fetch libass https://github.com/libass/libass.git 0.17.5 4a05d8127f525943ebf45fdc6497c9e665947f0d
(
    cd "$work/libass"
    ./autogen.sh
    ./configure --prefix="$prefix" --enable-shared --disable-static
    make -j"$jobs"
    make install
)

fetch libplacebo https://code.videolan.org/videolan/libplacebo.git v7.387.0 275f7dea27924cdd34ab2e6c20e448b6bc4fab65
meson_build libplacebo -Dvulkan=disabled -Dopengl=enabled -Dd3d11=disabled \
    -Ddemos=false -Dtests=false -Dlcms=disabled -Dshaderc=disabled -Dglslang=disabled

fetch mpv https://github.com/mpv-player/mpv.git v0.42.0 b0841e8c4d156b8403dc1876c4cbd9011eb583f3
# Audio goes through PulseAudio (which PipeWire also serves) and ALSA: a
# bundled PipeWire client looks for its plugins where Ubuntu keeps them and
# fails elsewhere. Halo's volume handles both outputs (AppVolume).
# mpv's own windows (X11, Wayland, DRM) are left out: Halo draws video through
# the OpenGL render API and hands mpv no display, so hardware decoding is
# FFmpeg's copy-back (vaapi-copy, nvdec-copy), which needs none of them. They
# would also need newer Wayland, libdrm and libdisplay-info than 22.04 has.
# Lua is built in only because Halo's ytdl=no needs the option to exist
# (MpvPlayer.cpp); Halo loads none of mpv's scripts.
meson_build mpv -Dlibmpv=true -Dcplayer=false -Dgpl=true \
    -Dlua=lua5.2 -Djavascript=disabled -Dlibarchive=disabled -Dlibbluray=disabled \
    -Ddvdnav=disabled -Dcdda=disabled -Drubberband=disabled -Dzimg=disabled \
    -Dlcms2=disabled -Dvulkan=disabled -Dmanpage-build=disabled \
    -Dpulse=enabled -Dalsa=enabled -Dpipewire=disabled -Djack=disabled \
    -Dgl=enabled -Dx11=disabled -Dwayland=disabled -Ddrm=disabled \
    -Duchardet=enabled

test -f "$prefix/lib/libmpv.so.2"
echo "libmpv is installed in $prefix"
