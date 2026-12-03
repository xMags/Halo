# libmpv, loaded at run time, and the rules for placing its picture. QtCore
# only: the window mpv paints is handed in as a native id.
halo_add_library(halo_player
    QT Core
    SOURCES
        layout/VideoMargin.h
        mpv/MpvApi.cpp
        mpv/MpvApi.h
        mpv/MpvHandle.cpp
        mpv/MpvHandle.h
        mpv/ScrubFrame.cpp
        mpv/ScrubFrame.h
        mpv/ScrubPreviewSource.cpp
        mpv/ScrubPreviewSource.h
        mpv/MpvPlayer.cpp
        mpv/MpvPlayer.h
)
target_include_directories(halo_player PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/mpv/include")

# Development builds read the subtitle fonts from the repository; a packaged
# build carries a fonts folder beside the executable.
target_compile_definitions(halo_player PRIVATE
    HALO_DEV_FONTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../desktop/fonts")

# Lets the app's QML module describe MpvPlayer to QML without this library
# knowing QML exists.
qt_extract_metatypes(halo_player)
