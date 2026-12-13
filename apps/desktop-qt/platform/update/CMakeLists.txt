# The installed app's updates, through the installer that installed it
# (Velopack on Windows), and the retired Halo app it replaces.
if(WIN32)
    set(_halo_update_sources win/VelopackUpdater.cpp win/OldInstallWin.cpp)
else()
    set(_halo_update_sources generic/NoUpdater.cpp generic/OldInstallGeneric.cpp)
endif()

halo_add_library(halo_platform_update
    QT Core
    # Headers are named "update/...", beside the other platform code.
    INCLUDE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.."
    SOURCES
        Updater.h
        OldInstall.h
        OldInstall.cpp
        OldAppData.h
        OldAppData.cpp
        ${_halo_update_sources}
    DEPENDS halo_core
)
if(WIN32)
    target_link_libraries(halo_platform_update PRIVATE halo_velopack ole32 shell32)
endif()
