#!/usr/bin/env bash
# Builds the Qt the Linux release ships: Qt 6.10.3, the Windows kit's version,
# shared and release-only, without the Windows kit's patches (they change
# DirectWrite and Direct3D 11 code and the raised text style, none of which
# Linux uses). Run inside the build image (Dockerfile).
#   build-qt.sh <prefix>
set -euo pipefail

prefix="$1"
work=/tmp/qt-work
version=6.10.3

# In build order, each at the commit its tag named when it was pinned: a moved
# tag fails the build instead of changing what ships.
modules=(
    "qtbase 7ddbc87d8e14ce51d2957ea72d0a6077593d5ff4"
    "qtshadertools 723bea08b53fe20acf026bce1a31168f202c5b6a"
    "qtdeclarative 3a714efe0672ae1ba06f09864f64957560c69b91"
    "qtsvg 77765f981c067cec8f250e13688e5be75ee94a1b"
    "qtimageformats cc5f5661ef75f08da7064227de38bab6cc3b857c"
    "qtwayland e07f1168b2d65ee191c5220ad14a524f6fa1f64c"
)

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

mkdir -p "$work"
for entry in "${modules[@]}"; do
    read -r module commit <<<"$entry"
    src="$work/src/$module"
    bld="$work/build/$module"
    git clone --quiet --depth 1 --branch "v$version" "https://code.qt.io/qt/$module.git" "$src"
    actual="$(git -C "$src" rev-parse HEAD)"
    if [[ "$actual" != "$commit" ]]; then
        echo "$module v$version is at $actual, not the pinned $commit" >&2
        exit 1
    fi
    mkdir -p "$bld"
    cd "$bld"
    if [[ "$module" == qtbase ]]; then
        # ICU is left out (Qt's own text boundaries are enough, and ICU would
        # add 30 MB). FreeType and fontconfig are the system's, so text
        # follows the desktop's font settings. OpenSSL is loaded at run time:
        # the AppImage carries libmpv's OpenSSL 3 (build-mpv.sh), which Qt
        # finds there. Vulkan is not used: Qt Quick and
        # mpv both draw with OpenGL on Linux.
        "$src/configure" -prefix "$prefix" -release -shared -opensource -confirm-license \
            -nomake examples -nomake tests \
            -no-icu -qt-harfbuzz -qt-pcre -qt-libpng -qt-libjpeg -qt-doubleconversion \
            -system-freetype -fontconfig -xcb -opengl desktop -no-feature-vulkan \
            -openssl-runtime -dbus-linked
    else
        "$prefix/bin/qt-configure-module" "$src"
    fi
    cmake --build . --parallel
    cmake --install .
    collect_licenses "$src" "$prefix/licenses/$module"
done
echo "Qt $version is installed in $prefix"
