cmake_minimum_required(VERSION 3.25)
project(Halo VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Network Gui Qml Quick QuickControls2 Svg Test)
# Windows: the video item wraps mpv's Direct3D 11 texture with QRhi and reads
# the swapchain's HDR format, both Qt private API (GuiPrivate). Used knowingly,
# pinned to the Qt version this is built with, and kept inside player/render.
# Linux's OpenGL path needs only public API. ShaderTools compiles the HDR
# compositor and the pictures drawn straight from their pixels (Windows) and
# the window's corners (Linux).
find_package(Qt6 REQUIRED COMPONENTS ShaderTools)
if(LINUX)
    # The desktop's services: screen saver, notifications, file manager.
    find_package(Qt6 REQUIRED COMPONENTS DBus)
endif()
if(WIN32)
    set(QT_NO_PRIVATE_MODULE_WARNING ON)
    find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)
endif()
qt_standard_project_setup(REQUIRES 6.8)

set(HALO_WINDOWS_ARM64 FALSE)
if(WIN32 AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|ARM64)$")
    set(HALO_WINDOWS_ARM64 TRUE)
endif()

# A libmpv shared library to copy beside the executable after the build
# (Windows: libmpv-2.dll). Defaults to the one in vendor/mpv, or in
# vendor/mpv-arm64 for Windows on ARM (see vendor/README.md), when it is
# there. Without one the app loads libmpv from the path in the HALO_LIBMPV
# environment variable (ignored when the app runs as administrator), and
# outside Windows from the system search path.
set(_halo_vendored_mpv_dir "${CMAKE_CURRENT_SOURCE_DIR}/vendor/mpv")
if(HALO_WINDOWS_ARM64)
    string(APPEND _halo_vendored_mpv_dir "-arm64")
endif()
set(_halo_vendored_mpv "${_halo_vendored_mpv_dir}/libmpv-2.dll")
if(WIN32 AND EXISTS "${_halo_vendored_mpv}")
    set(_halo_default_mpv "${_halo_vendored_mpv}")
else()
    set(_halo_default_mpv "")
endif()
set(HALO_MPV_LIBRARY "${_halo_default_mpv}" CACHE FILEPATH
    "libmpv shared library to copy beside the executable")

# libmpv loads the Vulkan loader at start-up. The graphics driver provides it
# on x64; Windows on ARM does not reliably have one, so it goes along.
set(_halo_default_vulkan "")
if(HALO_WINDOWS_ARM64 AND EXISTS "${_halo_vendored_mpv_dir}/vulkan-1.dll")
    set(_halo_default_vulkan "${_halo_vendored_mpv_dir}/vulkan-1.dll")
endif()
set(HALO_VULKAN_LIBRARY "${_halo_default_vulkan}" CACHE FILEPATH
    "Vulkan loader to copy beside the executable (Windows on ARM)")

# The Halo server this build signs in to. Defaults to HALO_SERVER_URL in the
# git-ignored .env.local (from .env.example), when that file is there; the
# environment variable of the same name overrides it at run time.
set(_halo_server_default "")
set(_halo_local_env "${CMAKE_CURRENT_SOURCE_DIR}/.env.local")
if(EXISTS "${_halo_local_env}")
    file(STRINGS "${_halo_local_env}" _halo_server_line REGEX "^HALO_SERVER_URL=")
    if(_halo_server_line)
        string(REGEX REPLACE "^HALO_SERVER_URL=" "" _halo_server_default "${_halo_server_line}")
        string(STRIP "${_halo_server_default}" _halo_server_default)
    endif()
endif()
set(HALO_SERVER_URL "${_halo_server_default}" CACHE STRING
    "The Halo server this build signs in to (an https URL)")

# Where the installed app (Windows) looks for its updates: a GitHub
# repository whose releases carry the installer's release files. Empty turns
# updates off. HALO_UPDATE_FEED in the environment overrides it at run time
# (a folder of release files, for testing an update).
set(HALO_UPDATE_FEED "https://github.com/xMags/Halo" CACHE STRING
    "The GitHub repository (or folder or URL of release files) updates come from")

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(HaloTargets)
include(QtKeychain)
include(Velopack)

# One tree for every QML module, so they and qmllint find each other.
set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml")
# With a static Qt (the Windows kit) the QML plugins an executable needs are
# linked into it, chosen by scanning QML when configuring. The interface's QML
# is in ui/ and is loaded by module name, which the scan cannot follow from
# C++, so it is pointed there.
set(QT_QML_IMPORT_SCANNER_EXTRA_ROOT_PATHS "${CMAKE_CURRENT_SOURCE_DIR}/ui")

enable_testing()

# Lowest layer first. Each folder is one library; see README for the rules on
# what each may use.
add_subdirectory(core)
add_subdirectory(player)
add_subdirectory(player/render)
add_subdirectory(platform/window)
add_subdirectory(platform/protect)
add_subdirectory(platform/instance)
add_subdirectory(platform/process)
add_subdirectory(platform/attention)
add_subdirectory(platform/update)
add_subdirectory(app)
add_subdirectory(ui)
add_subdirectory(tests)
qt_finalize_target(halo)

# `cpack` on Linux: a .deb that uses the distribution's Qt 6 and libmpv. The
# QML modules the interface imports are loaded at run time, so shlibdeps
# cannot see them and they are named here.
if(UNIX AND NOT APPLE)
    set(CPACK_GENERATOR DEB)
    set(CPACK_PACKAGE_NAME halo)
    set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
    set(CPACK_PACKAGE_CONTACT "Halo")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Halo, the native Halo desktop client")
    set(CPACK_DEBIAN_PACKAGE_SECTION video)
    set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
    set(CPACK_STRIP_FILES ON)
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    set(CPACK_DEBIAN_PACKAGE_DEPENDS
        "libmpv2, qml6-module-qtquick, qml6-module-qtquick-templates, qml6-module-qtquick-shapes, qml6-module-qtquick-window, qml6-module-qtquick-effects, qml6-module-qtquick-dialogs, qt6-svg-plugins, qt6-qpa-plugins, qt6-image-formats-plugins")
    include(CPack)
endif()
