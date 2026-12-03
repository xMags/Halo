# The two top-level windows that behave as one. This is the one library below
# the app that uses QtGui: it is made of windows.
if(WIN32)
    set(_halo_window_sources win/WindowPairWin.cpp win/WindowPairWin.h)
else()
    set(_halo_window_sources generic/WindowPairGeneric.cpp generic/WindowPairGeneric.h)
endif()

halo_add_library(halo_window
    QT Core Gui
    # Headers are named "window/...", leaving room for other platform code.
    INCLUDE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.."
    SOURCES
        WindowPair.h
        ${_halo_window_sources}
)
if(WIN32)
    target_link_libraries(halo_window PRIVATE dwmapi)
endif()
qt_extract_metatypes(halo_window)
