# The video picture as a Qt Quick item: mpv's render API drawing into the
# window's own graphics device. Windows: Direct3D 11; elsewhere OpenGL.
set(_halo_video_backend)
if(WIN32)
    set(_halo_video_backend
        d3d11/D3D11VideoRenderer.cpp
        d3d11/D3D11VideoRenderer.h)
else()
    set(_halo_video_backend
        gl/GlVideoRenderer.cpp
        gl/GlVideoRenderer.h)
endif()

halo_add_library(halo_video
    QT Quick
    DEPENDS halo_player
    INCLUDE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.."
    SOURCES
        RepaintRelay.cpp
        RepaintRelay.h
        VideoRenderer.h
        VideoSurface.cpp
        VideoSurface.h
        ${_halo_video_backend}
)
if(WIN32)
    target_link_libraries(halo_video PRIVATE Qt6::GuiPrivate d3d11)
endif()
qt_extract_metatypes(halo_video)
