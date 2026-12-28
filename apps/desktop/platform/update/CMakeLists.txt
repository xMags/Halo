# The installed app's updates, through the installer that installed it
# (Velopack: the Windows installer and the Linux AppImage), and the retired
# Halo app it replaces (Windows only).
if(TARGET halo_velopack)
    set(_halo_update_sources velopack/VelopackUpdater.cpp)
else()
    set(_halo_update_sources generic/NoUpdater.cpp)
endif()
if(WIN32)
    list(APPEND _halo_update_sources win/LinkSchemeWin.cpp win/OldInstallWin.cpp)
else()
    list(APPEND _halo_update_sources
        generic/LinkSchemeGeneric.cpp generic/OldInstallGeneric.cpp)
endif()

halo_add_library(halo_platform_update
    QT Core
    # Headers are named "update/...", beside the other platform code.
    INCLUDE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.."
    SOURCES
        Updater.h
        AppImageEntry.h
        AppImageEntry.cpp
        LinkScheme.h
        OldInstall.h
        OldInstall.cpp
        OldAppData.h
        OldAppData.cpp
        ${_halo_update_sources}
    DEPENDS halo_core
)
if(TARGET halo_velopack)
    target_link_libraries(halo_platform_update PRIVATE halo_velopack)
endif()
if(WIN32)
    target_link_libraries(halo_platform_update PRIVATE ole32 shell32)
endif()
