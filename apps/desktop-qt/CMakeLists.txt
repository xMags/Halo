cmake_minimum_required(VERSION 3.21)
project(HaloPreview LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.8 REQUIRED COMPONENTS Quick)
qt_standard_project_setup(REQUIRES 6.8)

# Optional: a libmpv shared library to copy beside the executable after the
# build (Windows: libmpv-2.dll). Without it the app looks for libmpv on the
# system search path, or at the path in the HALO_LIBMPV environment variable.
set(HALO_MPV_LIBRARY "" CACHE FILEPATH "libmpv shared library to copy beside the executable")

if(WIN32)
    set(HALO_WINDOW_PAIR_SOURCES
        platform/window/win/WindowPairWin.cpp
        platform/window/win/WindowPairWin.h
    )
else()
    set(HALO_WINDOW_PAIR_SOURCES
        platform/window/generic/WindowPairGeneric.cpp
        platform/window/generic/WindowPairGeneric.h
    )
endif()

qt_add_executable(halo-preview
    app/main.cpp
    app/diagnostics/SelfTest.cpp
    app/diagnostics/SelfTest.h
    player/layout/VideoMargin.h
    ${HALO_WINDOW_PAIR_SOURCES}
)

qt_add_qml_module(halo-preview
    URI Halo.Ui
    VERSION 1.0
    QML_FILES
        ui/Main.qml
    SOURCES
        player/mpv/MpvApi.cpp
        player/mpv/MpvApi.h
        player/mpv/MpvHandle.cpp
        player/mpv/MpvHandle.h
        player/mpv/MpvPlayer.cpp
        player/mpv/MpvPlayer.h
        platform/window/WindowPair.h
)

# player/mpv and platform/window are listed because Qt's generated QML type
# registration includes the annotated headers by bare file name.
target_include_directories(halo-preview PRIVATE
    app
    player
    player/mpv
    platform
    platform/window
    third_party/mpv/include
)

# Development builds read the subtitle fonts from the repository; a packaged
# build carries a fonts folder beside the executable.
target_compile_definitions(halo-preview PRIVATE
    HALO_DEV_FONTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../desktop/fonts"
)

target_link_libraries(halo-preview PRIVATE Qt6::Quick)
if(WIN32)
    target_link_libraries(halo-preview PRIVATE dwmapi)
endif()

if(MSVC)
    target_compile_options(halo-preview PRIVATE /W4 /permissive-)
else()
    target_compile_options(halo-preview PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(HALO_MPV_LIBRARY)
    add_custom_command(TARGET halo-preview POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${HALO_MPV_LIBRARY}" "$<TARGET_FILE_DIR:halo-preview>"
        VERBATIM)
endif()
