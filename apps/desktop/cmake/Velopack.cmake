# Velopack's C/C++ library: the installer's start-up hooks and the app's
# updates (MIT licence). The release archive is fetched at a pinned version
# and checked against its SHA-256. Windows x64 and ARM64 (the installers) and
# Linux x64 (the AppImage); other systems build without it
# (`platform/update/generic`).
#
# The archive's `vpk` packaging tool must be the same version: see
# scripts\package.ps1.
set(HALO_VELOPACK_VERSION "1.2.161")

set(_halo_velopack_linux FALSE)
if(LINUX AND CMAKE_SIZEOF_VOID_P EQUAL 8 AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    set(_halo_velopack_linux TRUE)
endif()
if(NOT ((WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 8) OR _halo_velopack_linux))
    return()
endif()

include(FetchContent)
FetchContent_Declare(velopack
    URL "https://github.com/velopack/velopack/releases/download/${HALO_VELOPACK_VERSION}/velopack_libc_${HALO_VELOPACK_VERSION}.zip"
    URL_HASH SHA256=31de8f2cf05a47bd5328a9f98b0c41aec1582156f6075f1058b26941f7f17c20
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(velopack)

add_library(halo_velopack STATIC IMPORTED GLOBAL)
set_target_properties(halo_velopack PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${velopack_SOURCE_DIR}/include")
if(_halo_velopack_linux)
    # Rust's standard library on glibc: threads, dynamic loading and maths.
    find_package(Threads REQUIRED)
    set_target_properties(halo_velopack PROPERTIES
        IMPORTED_LOCATION "${velopack_SOURCE_DIR}/lib-static/velopack_libc_linux_x64_gnu.a")
    target_link_libraries(halo_velopack INTERFACE Threads::Threads ${CMAKE_DL_LIBS} m)
    return()
endif()
set(_halo_velopack_arch x64)
if(HALO_WINDOWS_ARM64)
    set(_halo_velopack_arch arm64)
endif()
set_target_properties(halo_velopack PROPERTIES
    IMPORTED_LOCATION "${velopack_SOURCE_DIR}/lib-static/velopack_libc_win_${_halo_velopack_arch}_msvc.lib")
# The library is Rust built against the static C runtime (it names LIBCMT);
# Halo uses the DLL runtime, which provides the same functions. What Rust's
# standard library calls in Windows comes from these system libraries.
target_link_options(halo_velopack INTERFACE "/NODEFAULTLIB:LIBCMT")
target_link_libraries(halo_velopack INTERFACE
    advapi32 bcrypt crypt32 kernel32 ntdll ole32 oleaut32 secur32 shell32 user32
    userenv ws2_32)
