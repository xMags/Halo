#!/usr/bin/env bash
# Builds the Linux release inside the build image (Dockerfile): checks the
# build, installs it into an AppDir with the Qt and libmpv it needs, and packs
# that with Velopack into an AppImage plus its update packages. It publishes
# nothing. Started by scripts/package-appimage.ps1 or .sh, which mount:
#   /src    the repository, read-only
#   /build  a volume for the build tree, kept between runs
#   /out    where the release files go
#   package.sh [--no-check]
set -euo pipefail

app=/src/apps/desktop
build=/build/release
stage=/build/stage
out=/out
check=1
if [[ "${1:-}" == "--no-check" ]]; then
    check=0
fi

# vpk must be the version of the Velopack library the app links.
velopack="$(sed -n 's/^set(HALO_VELOPACK_VERSION "\([0-9.]*\)")$/\1/p' "$app/cmake/Velopack.cmake")"
vpk_version="$(vpk --help 2>/dev/null | sed -n 's/.*Velopack CLI \([0-9.]*\).*/\1/p' | head -n 1)"
if [[ -n "$vpk_version" && "$vpk_version" != "$velopack" ]]; then
    echo "vpk is $vpk_version but the app links Velopack $velopack; rebuild the image" >&2
    exit 1
fi
version="$(sed -n 's/^project(Halo VERSION \([0-9.]*\).*/\1/p' "$app/CMakeLists.txt")"

# libmpv is copied beside the executable, as on Windows. The checks find its
# own libraries in the image's prefix.
export LD_LIBRARY_PATH=/opt/mpv/lib
cmake -S "$app" --preset linux-gcc-release -B "$build" \
    -DHALO_MPV_LIBRARY=/opt/mpv/lib/libmpv.so.2
if [[ $check -eq 1 ]]; then
    # A virtual display with Mesa's software GL, as on a machine without a
    # GPU (README: HALO_MPV_SOFTWARE_GL).
    HALO_BUILD_DIR="$build" HALO_MPV_SOFTWARE_GL=1 \
        xvfb-run -a -s "-screen 0 1920x1080x24" dbus-run-session -- bash "$app/scripts/check.sh"
else
    cmake --build "$build"
fi

rm -rf "$stage"
appdir="$stage/Halo.AppDir"
# Stripped: the release build carries debug information (RelWithDebInfo),
# which would make up most of the AppImage.
cmake --install "$build" --prefix "$appdir/usr" --strip

# The libraries, Qt plugins (both window systems) and QML modules the app
# uses, without what every desktop has and must come from it (glibc, GL, X11,
# fontconfig, D-Bus, ...: linuxdeploy's exclude list).
# linuxdeploy finds libraries as the loader does: the image's Qt and libmpv
# are outside the system's paths.
export LD_LIBRARY_PATH=/opt/qt/lib:/opt/mpv/lib
export QMAKE=/opt/qt/bin/qmake
export QML_SOURCES_PATHS="$app/ui:$app/app/qml"
export EXTRA_PLATFORM_PLUGINS="libqwayland.so"
# The system's own core libraries stay the system's: GLib and what systemd
# is built on. Every desktop has them, under these names, and the keyring
# library Halo loads at run time (libsecret, through QtKeychain) links the
# system's newer copies, through GLib and libmount; an older bundled one,
# loaded first, keeps it from loading (newer libmount needs a newer
# libsystemd). They come in as dependencies of PulseAudio's client and of
# each other.
system_libraries=(
    'libglib-2.0.so*' 'libsystemd.so*' 'libgcrypt.so*' 'libcap.so*'
    'liblzma.so*' 'libzstd.so*' 'liblz4.so*' 'libffi.so*'
)
exclude=()
for library in "${system_libraries[@]}"; do
    exclude+=(--exclude-library "$library")
done
linuxdeploy --appdir "$appdir" "${exclude[@]}" \
    --executable "$appdir/usr/bin/halo" \
    --library /opt/mpv/lib/libmpv.so.2 \
    --desktop-file "$appdir/usr/share/applications/LastProjects.Halo.desktop" \
    --icon-file "$app/assets/linux/icons/256.png" --icon-filename LastProjects.Halo \
    --plugin qt

# The Wayland platform plugin opens no window without its shell integration
# (xdg-shell) and draws no OpenGL without its EGL integration; the Qt plugin
# copies neither. The decorations are for windows that do not draw their own
# frame, such as dialogs. Their libraries are then collected like the rest.
wayland_plugins=(
    wayland-shell-integration/libxdg-shell.so
    wayland-graphics-integration-client/libqt-plugin-wayland-egl.so
    wayland-decoration-client/libadwaita.so
    wayland-decoration-client/libbradient.so
)
deploy_args=()
for plugin in "${wayland_plugins[@]}"; do
    mkdir -p "$appdir/usr/plugins/$(dirname "$plugin")"
    cp "/opt/qt/plugins/$plugin" "$appdir/usr/plugins/$plugin"
    deploy_args+=(--deploy-deps-only "$appdir/usr/plugins/$plugin")
done
linuxdeploy --appdir "$appdir" "${exclude[@]}" "${deploy_args[@]}"

# The Qt plugin deploys Qt's own dependencies without the exclude list, so
# some come back with it: they are taken out again, and the build stops if
# any copy is left. With 22.04's copies loaded first, a newer system's
# libsecret cannot load, and the session is kept in memory only (signed out
# at every start).
for library in "${system_libraries[@]}"; do
    rm -f "$appdir"/usr/lib/$library
done
for library in "${system_libraries[@]}"; do
    if compgen -G "$appdir/usr/lib/$library" >/dev/null; then
        echo "A system library is still in the AppDir: $appdir/usr/lib/$library" >&2
        exit 1
    fi
done

# The licences of what the AppImage carries: Halo's own, and those of the
# libraries built from source in the image (Qt, libmpv and its libraries).
# linuxdeploy has already put each bundled system library's copyright file
# in usr/share/doc.
licenses="$appdir/usr/share/licenses"
mkdir -p "$licenses/halo" "$licenses/qt"
cp /src/LICENSE "$licenses/halo/LICENSE"
cp -r /opt/qt/licenses/. "$licenses/qt/"
cp -r /opt/mpv/share/licenses/. "$licenses/"

# The app loads libmpv from beside its executable (player/mpv/MpvApi.cpp);
# its own libraries stay in usr/lib, found through its run path.
rm -f "$appdir/usr/bin/libmpv.so.2"
mv "$appdir/usr/lib/libmpv.so.2" "$appdir/usr/bin/libmpv.so.2"
patchelf --set-rpath '$ORIGIN/../lib' "$appdir/usr/bin/libmpv.so.2"

# Nothing in the AppDir may need a newer glibc than the image's (2.35), or
# the AppImage would not start on the oldest distributions it is for.
newest="$(find "$appdir" -type f \( -name '*.so*' -o -perm -u+x \) -exec sh -c \
    'file -b "$1" | grep -q ELF && objdump -T "$1" 2>/dev/null' _ {} \; |
    grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -n 1)"
echo "Newest glibc symbol in the AppDir: $newest"
if [[ "$(printf '%s\nGLIBC_2.35\n' "$newest" | sort -V | tail -n 1)" != "GLIBC_2.35" ]]; then
    echo "The AppDir needs $newest, newer than 22.04's GLIBC_2.35" >&2
    exit 1
fi

releases="$out/releases"
rm -rf "$releases"
mkdir -p "$releases"
vpk pack --packId Halo --packVersion "$version" --packTitle Halo --packAuthors "Last Projects" \
    --runtime linux-x64 --packDir "$appdir" --mainExe halo \
    --outputDir "$releases"

# The AppImage again under the name the product site links, which carries
# the version (the feed's own copy keeps Velopack's fixed name).
rm -f "$out"/Halo_*_x86_64.AppImage
cp "$releases/Halo.AppImage" "$out/Halo_${version}_x86_64.AppImage"

# The container runs as root: on a Linux host the files go back to the person
# who started the build.
if [[ -n "${HALO_OUT_OWNER:-}" ]]; then
    chown -R "$HALO_OUT_OWNER" "$out"
fi
ls -l "$releases"
echo "Built Halo $version for Linux in $releases"
