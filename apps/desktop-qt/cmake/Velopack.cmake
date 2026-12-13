# Velopack's C/C++ library: the installer's start-up hooks and the app's
# updates (MIT licence). The release archive is fetched at a pinned version
# and checked against its SHA-256. Windows x64 only; other systems build
# without it (`platform/update/generic`).
#
# The archive's `vpk` packaging tool must be the same version: see
# scripts\package.ps1.
set(HALO_VELOPACK_VERSION "1.2.161")

if(NOT (WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 8))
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
    IMPORTED_LOCATION "${velopack_SOURCE_DIR}/lib-static/velopack_libc_win_x64_msvc.lib"
    INTERFACE_INCLUDE_DIRECTORIES "${velopack_SOURCE_DIR}/include")
# The library is Rust built against the static C runtime (it names LIBCMT);
# Halo uses the DLL runtime, which provides the same functions. What Rust's
# standard library calls in Windows comes from these system libraries.
target_link_options(halo_velopack INTERFACE "/NODEFAULTLIB:LIBCMT")
target_link_libraries(halo_velopack INTERFACE
    advapi32 bcrypt crypt32 kernel32 ntdll ole32 oleaut32 secur32 shell32 user32
    userenv ws2_32)
