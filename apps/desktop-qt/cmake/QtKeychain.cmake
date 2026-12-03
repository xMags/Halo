# QtKeychain: the system credential store (Windows Credential Manager, the
# Secret Service on Linux). Pinned to the commit of release v0.14.0.
include(FetchContent)

set(BUILD_WITH_QT6 ON CACHE BOOL "" FORCE)
set(BUILD_TEST_APPLICATION OFF CACHE BOOL "" FORCE)
set(BUILD_TRANSLATIONS OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(qtkeychain
    GIT_REPOSITORY https://github.com/frankosterfeld/qtkeychain.git
    GIT_TAG e63da2868465db18eb35a312b2635c26fdc46923
    EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(qtkeychain)

# Its headers are generated into its build folder and included by bare name.
target_include_directories(qt6keychain INTERFACE
    $<BUILD_INTERFACE:${qtkeychain_SOURCE_DIR}>
    $<BUILD_INTERFACE:${qtkeychain_BINARY_DIR}>
)
