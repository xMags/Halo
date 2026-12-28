# The application layer: what QML talks to, and the executable.
qt_add_library(halo_app STATIC)
qt_add_qml_module(halo_app
    URI Halo.App
    VERSION 1.0
    SOURCES
        art/AreaScale.cpp
        art/AreaScale.h
        art/Artwork.h
        art/ArtworkImageProvider.cpp
        art/DeadLinks.cpp
        art/DeadLinks.h
        art/ArtworkImageProvider.h
        art/CachedNetworkFactory.cpp
        art/CachedNetworkFactory.h
        art/LocalPictures.cpp
        art/LocalPictures.h
        art/SidecarPictures.cpp
        art/SidecarPictures.h
        art/HeroLogoJudge.cpp
        art/HeroLogoJudge.h
        art/LogoInk.cpp
        art/LogoInk.h
        models/AppData.cpp
        models/DownloadAttentionPresenter.cpp
        models/DownloadAttentionPresenter.h
        models/DownloadsModel.cpp
        models/DownloadsModel.h
        models/SheetSubject.cpp
        models/SheetSubject.h
        models/HistoryModel.cpp
        models/HistoryModel.h
        models/AllowanceModel.cpp
        models/AllowanceModel.h
        models/NoticeMap.h
        models/PlaybackGate.cpp
        models/PlaybackGate.h
        models/AppVolume.cpp
        models/AppVolume.h
        models/LineSpeedMeter.cpp
        models/LineSpeedMeter.h
        models/ScrubPreview.cpp
        models/ScrubPreview.h
        models/ScreenAwake.cpp
        models/ScreenAwake.h
        models/PresenceBridge.cpp
        models/PresenceBridge.h
        models/PersonModel.cpp
        models/PersonModel.h
        models/NextEpisode.cpp
        models/NextEpisode.h
        models/SettingsModel.cpp
        models/SettingsModel.h
        models/TmdbKeyModel.cpp
        models/TmdbKeyModel.h
        models/SearchModel.cpp
        models/SearchModel.h
        models/LibraryModel.cpp
        models/LibraryModel.h
        models/AppData.h
        models/CatalogPager.cpp
        models/CatalogPager.h
        models/EntryListModel.cpp
        models/EntryListModel.h
        models/DetailModel.cpp
        models/DetailModel.h
        models/SourcesModel.cpp
        models/SourcesModel.h
        models/PlayerPolicy.h
        models/Format.h
        models/PlayerChapters.cpp
        models/PlayerChapters.h
        models/PlayerTracks.cpp
        models/PlayerTracks.h
        models/PlaybackSession.cpp
        models/PlaybackSession.h
        models/HomeModel.cpp
        models/HomeModel.h
        auth/AccountPicture.cpp
        auth/AccountPicture.h
        auth/AppSession.cpp
        auth/AppSession.h
        auth/DesktopUrlOpener.h
        auth/DeviceDataMove.cpp
        auth/DeviceDataMove.h
        auth/SignInController.cpp
        auth/SignInController.h
        diagnostics/AuthSmoke.cpp
        diagnostics/AuthSmoke.h
        diagnostics/DisplayReport.cpp
        diagnostics/DisplayReport.h
        diagnostics/PlaybackStats.cpp
        diagnostics/PlaybackStats.h
        diagnostics/SelfTest.cpp
        diagnostics/SelfTest.h
        diagnostics/WindowPicture.cpp
        diagnostics/WindowPicture.h
        icons/IconImageProvider.cpp
        icons/IconImageProvider.h
        layout/PixelAlign.cpp
        layout/PixelAlign.h
        layout/PixelSnap.cpp
        layout/PixelSnap.h
        layout/WindowScale.cpp
        layout/WindowScale.h
        layout/ScrollHover.cpp
        layout/ScrollHover.h
        navigation/LinkOpener.cpp
        navigation/LinkOpener.h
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
        update/OldAppNotice.cpp
        update/OldAppNotice.h
        update/UpdateController.cpp
        update/UpdateController.h
        window/InitialWindowSize.cpp
        window/InitialWindowSize.h
        window/TextFocusRelease.cpp
        window/TextFocusRelease.h
)
qt_add_resources(halo_app "halo_fonts"
    PREFIX "/halo/fonts"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/../assets/fonts"
    FILES
        ../assets/fonts/Inter-Regular.otf
        ../assets/fonts/Inter-Medium.otf
        ../assets/fonts/Inter-SemiBold.otf
        ../assets/fonts/Inter-Bold.otf
        ../assets/fonts/Inter-ExtraBold.otf
        ../assets/fonts/JetBrainsMono-Regular.ttf
        ../assets/fonts/JetBrainsMono-Medium.ttf
        ../assets/fonts/JetBrainsMono-SemiBold.ttf
        ../assets/fonts/JetBrainsMono-Bold.ttf
        ../assets/fonts/JetBrainsMono-ExtraBold.ttf
)
target_include_directories(halo_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# Qt's generated QML type registration includes annotated headers by bare name.
target_include_directories(halo_app PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/models
    ${CMAKE_CURRENT_SOURCE_DIR}/auth
    ${CMAKE_CURRENT_SOURCE_DIR}/art
    ${CMAKE_CURRENT_SOURCE_DIR}/layout
    ${CMAKE_CURRENT_SOURCE_DIR}/navigation
    ${CMAKE_CURRENT_SOURCE_DIR}/qml
    ${CMAKE_CURRENT_SOURCE_DIR}/theme
    ${CMAKE_CURRENT_SOURCE_DIR}/update)
target_link_libraries(halo_app PUBLIC Qt6::Quick Qt6::QuickControls2 Qt6::Svg halo_core halo_player halo_video halo_window halo_platform_protect halo_platform_instance halo_platform_process halo_platform_attention halo_platform_update)
if(LINUX)
    # The file manager's service (DownloadsModel::showInFolder).
    target_link_libraries(halo_app PRIVATE Qt6::DBus)
endif()
halo_apply_warnings(halo_app)

# Finalized in the top-level CMakeLists.txt, once ui/ is read: with a static
# Qt that is when the QML plugins linked into it are chosen.
if(WIN32)
    qt_add_executable(halo MANUAL_FINALIZATION main.cpp halo.rc halo.manifest)
else()
    qt_add_executable(halo MANUAL_FINALIZATION main.cpp)
endif()
target_link_libraries(halo PRIVATE halo_app halo_appplugin halo_uiplugin)
target_compile_definitions(halo PRIVATE HALO_BUILT_IN_SERVER_URL="${HALO_SERVER_URL}"
                                                 HALO_APP_VERSION="${PROJECT_VERSION}"
                                                 HALO_UPDATE_FEED="${HALO_UPDATE_FEED}")
halo_apply_warnings(halo)
# A windowed program on Windows: no console opens with it. Check runs still
# print to a redirected stdout (the handles are inherited), and HALO_LOG
# writes the messages to a file.
set_target_properties(halo PROPERTIES
    WIN32_EXECUTABLE TRUE
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
# HaloPlayer.exe on Windows: Discord takes any program called halo.exe for the
# game of that name. `halo`, the target's own name, elsewhere.
if(WIN32)
    set_target_properties(halo PROPERTIES OUTPUT_NAME HaloPlayer)
endif()

set(_halo_player_libraries ${HALO_MPV_LIBRARY} ${HALO_VULKAN_LIBRARY})
if(_halo_player_libraries)
    add_custom_command(TARGET halo POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${_halo_player_libraries} "$<TARGET_FILE_DIR:halo>"
        VERBATIM)
endif()

# `cmake --install`: the executable and libmpv, so the folder runs on a
# machine without Qt. Qt is linked into the executable when the kit is static
# (the Windows kit); a shared kit's libraries, platform plugin and QML modules
# are copied beside it as windeployqt finds them. The fonts are compiled into
# the executable.
include(GNUInstallDirs)
if(WIN32)
    set(_halo_licenses "${CMAKE_INSTALL_BINDIR}/licenses")
    # libmpv's and its libraries' are kept here, Qt's in the kit
    # (scripts/build-qt.ps1); on Linux the build image holds both.
    install(DIRECTORY "${PROJECT_SOURCE_DIR}/packaging/windows/licenses/"
            DESTINATION "${_halo_licenses}")
    install(DIRECTORY "${QT6_INSTALL_PREFIX}/licenses/"
            DESTINATION "${_halo_licenses}/qt" OPTIONAL)
    # The C++ runtime the executable was built against, so a clean machine runs it.
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${CMAKE_INSTALL_BINDIR})
    include(InstallRequiredSystemLibraries)
    install(TARGETS halo RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    if(_halo_player_libraries)
        install(FILES ${_halo_player_libraries} DESTINATION ${CMAKE_INSTALL_BINDIR})
    endif()
    # Subtitle fonts for libass, found beside the executable (`bin/fonts`).
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../assets/fonts"
            DESTINATION ${CMAKE_INSTALL_BINDIR}
            FILES_MATCHING PATTERN "*.otf" PATTERN "*.ttf" PATTERN "OFL-*.txt" PATTERN "OFL-*.md")
    # A shared kit: windeployqt is run on the installed executable, scanning
    # the interface module's folder for the QML imports it needs
    # (QtQuick.Shapes, ...). The deploy helpers that Qt generates split a path
    # with a space in it.
    get_target_property(_halo_qt_core_type Qt6::Core TYPE)
    if(_halo_qt_core_type STREQUAL "SHARED_LIBRARY")
        install(CODE "
            execute_process(
                COMMAND \"${QT6_INSTALL_PREFIX}/bin/windeployqt.exe\"
                        \"\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}/HaloPlayer.exe\"
                        --qmldir \"${CMAKE_CURRENT_SOURCE_DIR}/../ui\"
                        --no-translations --no-system-d3d-compiler --no-opengl-sw
                        --no-compiler-runtime --force
                COMMAND_ERROR_IS_FATAL ANY)
        ")
    endif()
else()
    set(_halo_licenses "${CMAKE_INSTALL_DATADIR}/licenses")
    install(TARGETS halo RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../assets/fonts"
            DESTINATION ${CMAKE_INSTALL_BINDIR}
            FILES_MATCHING PATTERN "*.otf" PATTERN "*.ttf" PATTERN "OFL-*.txt" PATTERN "OFL-*.md")
    # The launcher and its icon, which the desktop shows for the window
    # (matched by the id `main.cpp` gives the app).
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/../assets/linux/LastProjects.Halo.desktop"
            DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    foreach(_halo_icon_size 16 24 32 48 64 128 256)
        install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/../assets/linux/icons/${_halo_icon_size}.png"
                DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${_halo_icon_size}x${_halo_icon_size}/apps
                RENAME LastProjects.Halo.png)
    endforeach()
endif()

# The licences of Halo and of what is compiled into it; NOTICE.txt says what
# a package carries and where its source is.
install(FILES "${PROJECT_SOURCE_DIR}/../../LICENSE"
              "${PROJECT_SOURCE_DIR}/packaging/licenses/NOTICE.txt"
              "${PROJECT_SOURCE_DIR}/packaging/licenses/velopack.txt"
        DESTINATION "${_halo_licenses}/halo")
install(FILES "${qtkeychain_SOURCE_DIR}/COPYING"
        DESTINATION "${_halo_licenses}/halo" RENAME qtkeychain.txt)
install(FILES "${PROJECT_SOURCE_DIR}/ui/icons/fluent/LICENSE"
        DESTINATION "${_halo_licenses}/halo" RENAME fluent-icons.txt)
