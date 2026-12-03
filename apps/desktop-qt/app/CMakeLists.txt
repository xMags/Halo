# The application layer: what QML talks to, and the executable.
qt_add_library(halo_app STATIC)
qt_add_qml_module(halo_app
    URI Halo.App
    VERSION 1.0
    SOURCES
        art/Artwork.h
        models/AppData.cpp
        models/DownloadsModel.cpp
        models/DownloadsModel.h
        models/HistoryModel.cpp
        models/HistoryModel.h
        models/SettingsModel.cpp
        models/SettingsModel.h
        models/SearchModel.cpp
        models/SearchModel.h
        models/LibraryModel.cpp
        models/LibraryModel.h
        models/AppData.h
        models/CatalogPager.cpp
        models/CatalogPager.h
        models/DetailModel.cpp
        models/DetailModel.h
        models/SourcesModel.cpp
        models/SourcesModel.h
        models/PlayerTracks.cpp
        models/PlayerTracks.h
        models/PlaybackSession.cpp
        models/PlaybackSession.h
        models/HomeModel.cpp
        models/HomeModel.h
        auth/AppSession.cpp
        auth/AppSession.h
        auth/DesktopUrlOpener.h
        auth/SignInController.cpp
        auth/SignInController.h
        diagnostics/AuthSmoke.cpp
        diagnostics/AuthSmoke.h
        diagnostics/SelfTest.cpp
        diagnostics/SelfTest.h
        icons/IconImageProvider.cpp
        icons/IconImageProvider.h
        navigation/Navigator.cpp
        navigation/Navigator.h
        qml/ForeignTypes.h
        theme/Fonts.cpp
        theme/Fonts.h
        theme/HaloTheme.cpp
        theme/HaloTheme.h
        theme/Palette.cpp
        theme/Palette.h
        theme/ThemeContext.cpp
        theme/ThemeContext.h
)
qt_add_resources(halo_app "halo_fonts"
    PREFIX "/halo/fonts"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/../assets/fonts"
    FILES
        ../assets/fonts/Inter-Bold.otf
        ../assets/fonts/Inter-Regular.otf
        ../assets/fonts/JetBrainsMono-Regular.ttf
)
target_include_directories(halo_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# Qt's generated QML type registration includes annotated headers by bare name.
target_include_directories(halo_app PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/models
    ${CMAKE_CURRENT_SOURCE_DIR}/auth
    ${CMAKE_CURRENT_SOURCE_DIR}/art
    ${CMAKE_CURRENT_SOURCE_DIR}/navigation
    ${CMAKE_CURRENT_SOURCE_DIR}/qml
    ${CMAKE_CURRENT_SOURCE_DIR}/theme)
target_link_libraries(halo_app PUBLIC Qt6::Quick Qt6::QuickControls2 Qt6::Svg halo_core halo_player halo_window halo_platform_protect halo_platform_instance halo_platform_process)
halo_apply_warnings(halo_app)

qt_add_executable(halo-preview main.cpp)
target_link_libraries(halo-preview PRIVATE halo_app halo_appplugin halo_uiplugin)
target_compile_definitions(halo-preview PRIVATE HALO_BUILT_IN_SERVER_URL="${HALO_SERVER_URL}"
                                                 HALO_APP_VERSION="${PROJECT_VERSION}")
halo_apply_warnings(halo-preview)
set_target_properties(halo-preview PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

if(HALO_MPV_LIBRARY)
    add_custom_command(TARGET halo-preview POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${HALO_MPV_LIBRARY}" "$<TARGET_FILE_DIR:halo-preview>"
        VERBATIM)
endif()
