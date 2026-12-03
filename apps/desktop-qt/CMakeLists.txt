cmake_minimum_required(VERSION 3.21)
project(HaloQt LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.8 REQUIRED COMPONENTS Quick OpenGL)
qt_standard_project_setup(REQUIRES 6.8)

# Optional: a libmpv shared library to copy beside the executable after the
# build (Windows: libmpv-2.dll). Without it the app looks for libmpv on the
# system search path, or at the path in the HALO_LIBMPV environment variable.
set(HALO_MPV_LIBRARY "" CACHE FILEPATH "libmpv shared library to copy beside the executable")

qt_add_executable(halo-qt
    src/main.cpp
    src/diagnostics/SelfTest.cpp
    src/diagnostics/SelfTest.h
)

qt_add_qml_module(halo-qt
    URI Halo.Prototype
    VERSION 1.0
    QML_FILES
        qml/Main.qml
    SOURCES
        src/mpv/MpvApi.cpp
        src/mpv/MpvApi.h
        src/mpv/MpvHandle.cpp
        src/mpv/MpvHandle.h
        src/mpv/MpvPlayer.cpp
        src/mpv/MpvPlayer.h
        src/mpv/MpvVideoItem.cpp
        src/mpv/MpvVideoItem.h
)

# src/mpv is listed because Qt's generated QML type registration includes the
# annotated headers by bare file name.
target_include_directories(halo-qt PRIVATE
    src
    src/mpv
    third_party/mpv/include
)

target_link_libraries(halo-qt PRIVATE Qt6::Quick Qt6::OpenGL)

if(MSVC)
    target_compile_options(halo-qt PRIVATE /W4 /permissive-)
else()
    target_compile_options(halo-qt PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(HALO_MPV_LIBRARY)
    add_custom_command(TARGET halo-qt POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${HALO_MPV_LIBRARY}" "$<TARGET_FILE_DIR:halo-qt>"
        VERBATIM)
endif()
