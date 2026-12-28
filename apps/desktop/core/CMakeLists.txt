# Everything that is not user interface or a platform call: QtCore and
# QtNetwork only.
halo_add_library(halo_core
    QT Core Network
    SOURCES
        addons/AddonList.cpp
        addons/AddonList.h
        addons/AddonNormalize.cpp
        addons/AddonNormalize.h
        addons/AddonProtocol.cpp
        addons/AddonProtocol.h
        addons/AddonResolver.cpp
        addons/AddonResolver.h
        addons/AddonSummary.cpp
        addons/AddonSummary.h
        addons/ProvidedAddons.cpp
        addons/ProvidedAddons.h
        addons/TurnedOffAddons.cpp
        addons/TurnedOffAddons.h
        async/CallGroup.h
        async/Reply.h
        auth/AccountLabel.cpp
        auth/AccountLabel.h
        auth/BrowserSignIn.cpp
        auth/BrowserSignIn.h
        auth/DefaultAddons.cpp
        auth/DefaultAddons.h
        auth/LocalAuth.cpp
        auth/LocalAuth.h
        auth/LoopbackListener.cpp
        auth/LoopbackListener.h
        auth/OidcAuth.cpp
        auth/OidcAuth.h
        auth/Pkce.cpp
        auth/Pkce.h
        auth/ServerAddress.cpp
        auth/ServerAddress.h
        auth/SessionManager.cpp
        auth/SessionManager.h
        auth/SignInAddon.h
        auth/SignInFailure.cpp
        auth/SignInFailure.h
        auth/UrlOpener.h
        art/ArtworkUrl.cpp
        art/ArtworkUrl.h
        api/Codec.cpp
        api/Codec.h
        api/AccountBackend.cpp
        api/AccountBackend.h
        api/HaloClient.cpp
        api/HaloClient.h
        api/Backend.h
        api/Bounded.h
        api/PlaybackRules.cpp
        api/PlaybackRules.h
        api/Json.cpp
        api/Json.h
        api/TokenProvider.h
        api/Types.h
        browse/CatalogPaging.cpp
        browse/CatalogPaging.h
        device/AccountMove.cpp
        device/AccountMove.h
        device/DeviceBackend.cpp
        device/DeviceBackend.h
        device/DeviceMode.cpp
        device/DeviceMode.h
        device/DeviceRecords.cpp
        device/DeviceRecords.h
        device/DeviceStore.cpp
        device/DeviceStore.h
        device/TmdbKeyStore.cpp
        device/TmdbKeyStore.h
        diagnostics/CrashLog.cpp
        diagnostics/CrashLog.h
        search/SearchInput.cpp
        search/SearchInput.h
        search/SearchBoard.cpp
        search/SearchBoard.h
        discord/IpcTransport.cpp
        discord/IpcTransport.h
        discord/PresenceService.cpp
        discord/PresenceService.h
        discord/PresencePolicy.cpp
        discord/PresencePolicy.h
        people/ClosestPeople.cpp
        people/ClosestPeople.h
        people/PeopleAnswers.cpp
        people/PeopleAnswers.h
        people/PeopleReaders.cpp
        people/PeopleReaders.h
        people/PeopleRows.cpp
        people/PeopleRows.h
        people/TmdbClient.cpp
        people/TmdbClient.h
        magnets/MagnetPolicy.cpp
        magnets/MagnetPolicy.h
        magnets/MagnetReaders.cpp
        magnets/MagnetReaders.h
        history/WatchMarks.cpp
        history/WatchMarks.h
        history/HistoryRows.cpp
        history/HistoryRows.h
        browse/SimilarTitles.cpp
        browse/SimilarTitles.h
        browse/DetailFacts.cpp
        browse/DetailFacts.h
        browse/HeroLogoPolicy.cpp
        browse/HeroLogoPolicy.h
        browse/HomeRows.cpp
        browse/SourcePresentation.cpp
        browse/SourcePresentation.h
        browse/HomeRows.h
        downloads/Adoption.cpp
        downloads/Adoption.h
        downloads/Containment.cpp
        downloads/Containment.h
        downloads/DataProtector.h
        downloads/DefaultFolder.cpp
        downloads/DefaultFolder.h
        downloads/DownloadAttention.cpp
        downloads/DownloadAttention.h
        downloads/DownloadEngine.cpp
        downloads/DownloadEngine.h
        downloads/DownloadsPresentation.cpp
        downloads/DownloadsPresentation.h
        downloads/DownloadService.cpp
        downloads/DownloadService.h
        downloads/DownloadTypes.cpp
        downloads/DownloadTypes.h
        downloads/HttpAnswer.cpp
        downloads/HttpAnswer.h
        downloads/Naming.cpp
        downloads/Naming.h
        downloads/PictureEncoder.h
        downloads/FileSync.cpp
        downloads/FileSync.h
        downloads/SpaceWatch.cpp
        downloads/SpaceWatch.h
        downloads/SegmentedRun.cpp
        downloads/SegmentedRun.h
        downloads/SegmentPlan.cpp
        downloads/SegmentPlan.h
        downloads/SegmentTable.cpp
        downloads/SegmentTable.h
        downloads/RateWindow.cpp
        downloads/RateWindow.h
        downloads/Redirect.cpp
        downloads/Redirect.h
        error/Error.cpp
        error/Error.h
        net/CrossHostRequest.cpp
        net/CrossHostRequest.h
        net/HttpTransport.cpp
        net/HttpTransport.h
        net/NetworkTransport.cpp
        net/NetworkTransport.h
        secrets/PiecedSecretStore.cpp
        secrets/PiecedSecretStore.h
        secrets/SecretStore.cpp
        secrets/SecretStore.h
        rules/RequestHeaders.cpp
        rules/RequestHeaders.h
        rules/LineSampler.cpp
        rules/LineSampler.h
        rules/NextVideo.cpp
        rules/NextVideo.h
        rules/PlayerRules.cpp
        rules/PlayerRules.h
        rules/Ranking.cpp
        rules/Ranking.h
        rules/SearchResults.cpp
        rules/SearchResults.h
        links/HaloLink.cpp
        links/HaloLink.h
        rules/PlayableSource.cpp
        rules/PlayableSource.h
        rules/Chapters.cpp
        rules/Chapters.h
        rules/StatusVideo.cpp
        rules/StatusVideo.h
        rules/StreamInfo.cpp
        rules/StreamInfo.h
        subtitles/SubtitleFiles.cpp
        subtitles/SubtitleFiles.h
        subtitles/SubtitleMemory.cpp
        subtitles/SubtitleMemory.h
        subtitles/Languages.cpp
        subtitles/Languages.h
        subtitles/SubtitleLook.cpp
        subtitles/SubtitleLook.h
        subtitles/TrackGroups.cpp
        subtitles/TrackGroups.h
        subtitles/TrackTitles.cpp
        subtitles/TrackTitles.h
        subtitles/VideoHash.cpp
        subtitles/VideoHash.h
        sync/CatalogCache.cpp
        sync/CatalogCache.h
        sync/Capabilities.cpp
        sync/Capabilities.h
        sync/ClientSource.h
        sync/LocalPrefs.cpp
        sync/LocalPrefs.h
        sync/Repositories.cpp
        sync/Repositories.h
        sync/SyncedSettings.cpp
        sync/SyncedSettings.h
        sync/WatchOutbox.cpp
        sync/WatchOutbox.h
        rules/ActionEntries.cpp
        rules/ActionEntries.h
)
# Built here so a break in the pinned dependency shows up at once; the secret
# store that uses it is part of this library.
target_link_libraries(halo_core PRIVATE qt6keychain)
qt_add_resources(halo_core "halo_core_resources"
    PREFIX "/halo/core"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/resources"
    FILES resources/callback_page.html
)

# Sign-in add-ons from the git-ignored `local/desktop` folder, when it is
# there. Its `addons.cmake` sets HALO_LOCAL_ADDON_SOURCES (the sources, which
# define `installedSignInAddons`) and HALO_LOCAL_ADDON_TESTS (`name=file`
# pairs, built by tests/CMakeLists.txt). Without it the public stub is built.
set(HALO_LOCAL_ADDONS_DIR "${CMAKE_SOURCE_DIR}/../../local/desktop"
    CACHE PATH "Folder of local sign-in add-ons")
if(EXISTS "${HALO_LOCAL_ADDONS_DIR}/addons.cmake")
    include("${HALO_LOCAL_ADDONS_DIR}/addons.cmake")
    target_sources(halo_core PRIVATE ${HALO_LOCAL_ADDON_SOURCES})
    set(HALO_LOCAL_ADDON_TESTS ${HALO_LOCAL_ADDON_TESTS} PARENT_SCOPE)
    message(STATUS "Sign-in add-ons: ${HALO_LOCAL_ADDONS_DIR}")
else()
    target_sources(halo_core PRIVATE auth/InstalledSignInAddons.cpp)
    message(STATUS "Sign-in add-ons: none (no ${HALO_LOCAL_ADDONS_DIR}/addons.cmake)")
endif()
