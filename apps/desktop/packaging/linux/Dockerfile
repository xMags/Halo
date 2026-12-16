# The Linux release's build image: Ubuntu 22.04 (glibc 2.35), so the AppImage
# runs on every distribution from about 2022 on. Qt and libmpv are built from
# source here, at pinned commits, because 22.04 carries neither at a version
# Halo needs. GCC 12 is 22.04's own compiler: every later distribution has a
# libstdc++ at least that new, so the AppImage needs none of its own.
#
# Built and run by scripts/package-appimage.ps1 (Windows) and
# scripts/package-appimage.sh (Linux). The Qt and mpv stages are cached
# layers: they rebuild only when their script here changes.

FROM ubuntu:22.04@sha256:a0b716734eb8e9685ff19798fd8a66c14d38b58ecc58a297e15adf5e10af012d AS base

ARG DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        ca-certificates curl git file xz-utils patchelf pkg-config \
        build-essential gcc-12 g++-12 nasm python3 python3-pip \
        autoconf automake libtool \
        # Qt: OpenGL, X11, Wayland, fonts, D-Bus
        libgl-dev libegl-dev libglx-dev libfontconfig1-dev libfreetype-dev \
        libx11-dev libx11-xcb-dev libxext-dev libxfixes-dev libxi-dev \
        libxrender-dev libxrandr-dev libxkbcommon-dev libxkbcommon-x11-dev \
        libxcb1-dev libxcb-cursor-dev libxcb-glx0-dev libxcb-icccm4-dev \
        libxcb-image0-dev libxcb-keysyms1-dev libxcb-randr0-dev \
        libxcb-render-util0-dev libxcb-shape0-dev libxcb-shm0-dev \
        libxcb-sync-dev libxcb-util-dev libxcb-xfixes0-dev libxcb-xinerama0-dev \
        libxcb-xkb-dev libxcb-xinput-dev libwayland-dev wayland-protocols \
        libdbus-1-dev libglib2.0-dev libssl-dev \
        # Halo: the Secret Service through QtKeychain
        libsecret-1-dev \
        # mpv: hardware decoding, audio, subtitles
        libva-dev libvdpau-dev libdrm-dev libpulse-dev libasound2-dev \
        libfribidi-dev libharfbuzz-dev libuchardet-dev \
    && rm -rf /var/lib/apt/lists/* \
    && update-alternatives --install /usr/bin/gcc gcc /usr/bin/gcc-12 100 \
    && update-alternatives --install /usr/bin/g++ g++ /usr/bin/g++-12 100 \
    && update-alternatives --install /usr/bin/cc cc /usr/bin/gcc-12 100 \
    && update-alternatives --install /usr/bin/c++ c++ /usr/bin/g++-12 100
# 22.04's CMake (3.22) and Meson (0.61) are older than Halo, Qt and mpv need.
RUN pip3 install --no-cache-dir cmake==3.31.6 ninja==1.11.1.4 meson==1.7.0 Jinja2==3.1.6

FROM base AS qt
COPY build-qt.sh /tmp/build-qt.sh
RUN bash /tmp/build-qt.sh /opt/qt && rm -rf /tmp/qt-work

FROM base AS mpv
# Lua only so that mpv has the options Halo sets (ytdl): Halo loads none of
# mpv's scripts (load-scripts=no), as with the Windows build's libmpv.
ARG DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends liblua5.2-dev \
    && rm -rf /var/lib/apt/lists/*
COPY build-mpv.sh /tmp/build-mpv.sh
RUN bash /tmp/build-mpv.sh /opt/mpv && rm -rf /tmp/mpv-work

FROM base
COPY --from=qt /opt/qt /opt/qt
COPY --from=mpv /opt/mpv /opt/mpv

ARG DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
        # The checks' display: a virtual X server with Mesa's software GL.
        xvfb xauth libgl1-mesa-dri dbus-x11 \
        # libmpv's Lua, which linuxdeploy bundles
        liblua5.2-0 \
        # Velopack's vpk packaging tool runs on .NET and builds the
        # AppImage's file system with mksquashfs.
        dotnet-sdk-8.0 squashfs-tools \
    && rm -rf /var/lib/apt/lists/*

# vpk at the version of the Velopack library the app links
# (cmake/Velopack.cmake); package.sh checks that they match.
ARG VPK_VERSION=1.2.161
ENV DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_NOLOGO=1
RUN dotnet tool install vpk --version ${VPK_VERSION} --tool-path /opt/vpk

# linuxdeploy and its Qt plugin collect the libraries, Qt plugins and QML
# modules into the AppDir. Pinned releases, checked against their SHA-256,
# and unpacked because a container has no FUSE to mount an AppImage.
RUN set -eu; mkdir -p /opt/linuxdeploy; cd /opt/linuxdeploy; \
    fetch() { curl -fsSL -o "$1" "$2"; echo "$3  $1" | sha256sum -c -; \
              chmod +x "$1"; ./"$1" --appimage-extract >/dev/null; mv squashfs-root "${1%.AppImage}"; rm "$1"; }; \
    fetch linuxdeploy.AppImage \
        https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-x86_64.AppImage \
        c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d; \
    fetch linuxdeploy-plugin-qt.AppImage \
        https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/1-alpha-20250213-1/linuxdeploy-plugin-qt-x86_64.AppImage \
        15106be885c1c48a021198e7e1e9a48ce9d02a86dd0a1848f00bdbf3c1c92724; \
    ln -s /opt/linuxdeploy/linuxdeploy/AppRun /usr/local/bin/linuxdeploy; \
    ln -s /opt/linuxdeploy/linuxdeploy-plugin-qt/AppRun /usr/local/bin/linuxdeploy-plugin-qt

ENV PATH=/opt/qt/bin:/opt/vpk:$PATH \
    CMAKE_PREFIX_PATH=/opt/qt \
    PKG_CONFIG_PATH=/opt/mpv/lib/pkgconfig
