# How the app shows its downloads outside its window: the progress on its
# taskbar button and a notification when one finishes.
if(WIN32)
    set(_halo_attention_sources win/AttentionSurfaceWin.cpp)
elseif(LINUX)
    set(_halo_attention_sources linux/AttentionSurfaceLinux.cpp)
else()
    set(_halo_attention_sources generic/AttentionSurfaceGeneric.cpp)
endif()

halo_add_library(halo_platform_attention
    QT Core Gui
    # Headers are named "attention/...", beside the other platform code.
    INCLUDE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.."
    SOURCES
        AttentionSurface.h
        ${_halo_attention_sources}
    DEPENDS halo_core
)
if(WIN32)
    # C++/WinRT for the notifications, COM for the taskbar button.
    target_link_libraries(halo_platform_attention PRIVATE WindowsApp ole32)
elseif(LINUX)
    # The desktop's notifications and the dock's launcher entry.
    target_link_libraries(halo_platform_attention PRIVATE Qt6::DBus)
endif()
