# The app's one top-level window: its frame, state and title-bar moves.
if(WIN32)
    set(_halo_window_sources win/AppWindowWin.cpp win/AppWindowWin.h)
else()
    set(_halo_window_sources generic/AppWindowGeneric.cpp generic/AppWindowGeneric.h
        generic/CaptionLayout.cpp generic/CaptionLayout.h)
endif()

halo_add_library(halo_window
    QT Core Gui
    # Headers are named "window/...", leaving room for other platform code.
    INCLUDE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.."
    SOURCES
        AppWindow.h
        ${_halo_window_sources}
)
qt_extract_metatypes(halo_window)
if(WIN32)
    # DwmSetWindowAttribute, for the window's border colour.
    target_link_libraries(halo_window PRIVATE dwmapi)
elseif(LINUX)
    # The desktop's window-button layout, from the settings portal.
    target_link_libraries(halo_window PRIVATE Qt6::DBus)
    target_compile_definitions(halo_window PRIVATE HALO_CAPTION_LAYOUT_PORTAL)
endif()
