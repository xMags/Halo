halo_add_test(tst_core_error
    SOURCES core/tst_error.cpp
    DEPENDS halo_core)

# The rule vectors shared with the TypeScript tests.
set(HALO_VECTORS_DIR "${CMAKE_SOURCE_DIR}/../../packages/core/test/vectors")

halo_add_test(tst_core_player_rules
    SOURCES core/tst_player_rules.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_action_entries
    SOURCES core/tst_action_entries.cpp
    DEPENDS halo_core)
target_compile_definitions(tst_core_action_entries PRIVATE HALO_VECTORS_DIR="${HALO_VECTORS_DIR}")

halo_add_test(tst_core_descriptions
    SOURCES core/tst_descriptions.cpp
    DEPENDS halo_core)
target_compile_definitions(tst_core_descriptions PRIVATE HALO_VECTORS_DIR="${HALO_VECTORS_DIR}")

halo_add_test(tst_core_addons
    SOURCES core/tst_addons.cpp core/RouteTransport.h
    DEPENDS halo_core)

halo_add_test(tst_core_device_backend
    SOURCES core/tst_device_backend.cpp core/RouteTransport.h
    DEPENDS halo_core)
target_compile_definitions(tst_core_device_backend PRIVATE HALO_VECTORS_DIR="${HALO_VECTORS_DIR}")

halo_add_test(tst_core_account_backend
    SOURCES core/tst_account_backend.cpp core/RouteTransport.h
    DEPENDS halo_core)

halo_add_test(tst_core_tmdb
    SOURCES core/tst_tmdb.cpp core/RouteTransport.h
    DEPENDS halo_core)
target_compile_definitions(tst_core_tmdb PRIVATE HALO_VECTORS_DIR="${HALO_VECTORS_DIR}")

halo_add_test(tst_core_adoption
    SOURCES core/tst_adoption.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_account_move
    SOURCES core/tst_account_move.cpp core/FakeTransport.h core/RouteTransport.h
    DEPENDS halo_core)

halo_add_test(tst_core_halo_client
    SOURCES core/tst_halo_client.cpp
    DEPENDS halo_core)

# Needs the fixture server; skips itself when it is not running.
halo_add_test(tst_core_fixture_contract
    SOURCES core/tst_fixture_contract.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_secret_store
    SOURCES core/tst_secret_store.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_sign_in_rules
    SOURCES core/tst_sign_in_rules.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_local_auth
    SOURCES core/tst_local_auth.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_oidc_auth
    SOURCES core/tst_oidc_auth.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_session_manager
    SOURCES core/tst_session_manager.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_rules
    SOURCES core/tst_rules.cpp
    DEPENDS halo_core)
target_compile_definitions(tst_core_rules PRIVATE HALO_VECTORS_DIR="${HALO_VECTORS_DIR}")

halo_add_test(tst_core_line_sampler
    SOURCES core/tst_line_sampler.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_video_hash
    SOURCES core/tst_video_hash.cpp
    DEPENDS halo_core)
target_compile_definitions(tst_core_video_hash PRIVATE HALO_VECTORS_DIR="${HALO_VECTORS_DIR}")

halo_add_test(tst_core_network_transport
    SOURCES core/tst_network_transport.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_sync
    SOURCES core/tst_sync.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_home_rows
    SOURCES core/tst_home_rows.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_search_input
    SOURCES core/tst_search_input.cpp
    DEPENDS halo_core)
target_compile_definitions(tst_core_search_input PRIVATE HALO_VECTORS_DIR="${HALO_VECTORS_DIR}")

halo_add_test(tst_core_search_board
    SOURCES core/tst_search_board.cpp
    DEPENDS halo_core)
target_compile_definitions(tst_core_search_board PRIVATE HALO_VECTORS_DIR="${HALO_VECTORS_DIR}")

halo_add_test(tst_core_discord_policy
    SOURCES core/tst_discord_policy.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_discord_service
    SOURCES core/tst_discord_service.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_people_rows
    SOURCES core/tst_people_rows.cpp
    DEPENDS halo_core)
target_compile_definitions(tst_core_people_rows PRIVATE HALO_VECTORS_DIR="${HALO_VECTORS_DIR}")

# The people readers bound, clean and refuse what a server sends.
halo_add_test(tst_core_people_readers
    SOURCES core/tst_people_readers.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_magnets
    SOURCES core/tst_magnets.cpp
    DEPENDS halo_core)
target_compile_definitions(tst_core_magnets PRIVATE HALO_VECTORS_DIR="${HALO_VECTORS_DIR}")

halo_add_test(tst_core_watch_marks
    SOURCES core/tst_watch_marks.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_history_rows
    SOURCES core/tst_history_rows.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_similar_titles
    SOURCES core/tst_similar_titles.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_hero_logo_policy
    SOURCES core/tst_hero_logo_policy.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_detail_facts
    SOURCES core/tst_detail_facts.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_source_presentation
    SOURCES core/tst_source_presentation.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_downloads_pure
    SOURCES core/tst_downloads_pure.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_download_engine
    SOURCES core/tst_download_engine.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_subtitle_files
    SOURCES core/tst_subtitle_files.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_playable_source
    SOURCES core/tst_playable_source.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_segment_plan
    SOURCES core/tst_segment_plan.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_segment_table
    SOURCES core/tst_segment_table.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_download_segmented
    SOURCES core/tst_download_segmented.cpp
    DEPENDS halo_core)

# A separate process that the kill test terminates mid-download.
add_executable(halo_download_probe core/download_probe.cpp)
target_link_libraries(halo_download_probe PRIVATE halo_core Qt6::Core)
target_compile_features(halo_download_probe PRIVATE cxx_std_23)

halo_add_test(tst_core_download_kill
    SOURCES core/tst_download_kill.cpp
    DEPENDS halo_core)
add_dependencies(tst_core_download_kill halo_download_probe)
target_compile_definitions(tst_core_download_kill PRIVATE
    HALO_DOWNLOAD_PROBE="$<TARGET_FILE:halo_download_probe>")

halo_add_test(tst_core_download_import
    SOURCES core/tst_download_import.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_request_headers
    SOURCES core/tst_request_headers.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_subtitle_memory
    SOURCES core/tst_subtitle_memory.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_track_titles
    SOURCES core/tst_track_titles.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_downloads_presentation
    SOURCES core/tst_downloads_presentation.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_download_service
    SOURCES core/tst_download_service.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_artwork_url
    SOURCES core/tst_artwork_url.cpp
    DEPENDS halo_core)

halo_add_test(tst_core_crash_log
    SOURCES core/tst_crash_log.cpp
    DEPENDS halo_core)

halo_add_test(tst_halo_link
    SOURCES core/tst_halo_link.cpp
    DEPENDS halo_core)

halo_add_test(tst_scrub_frame
    SOURCES core/tst_scrub_frame.cpp
    DEPENDS halo_player)

halo_add_test(tst_playback_end
    SOURCES core/tst_playback_end.cpp
    DEPENDS halo_player)

halo_add_test(tst_decoder_watch
    SOURCES core/tst_decoder_watch.cpp
    DEPENDS halo_player)

halo_add_test(tst_decoder_memory
    SOURCES core/tst_decoder_memory.cpp
    DEPENDS halo_player)

# Over a real libmpv: the one configured, or on Linux the system's, which
# the app loads from the library search path.
if(HALO_MPV_LIBRARY OR LINUX)
    halo_add_test(tst_mpv_player
        SOURCES video/tst_mpv_player.cpp
        DEPENDS halo_player)

    # The seek bar under a real pointer, over a real player.
    halo_add_test(tst_ui_seek_bar GUI
        SOURCES ui/tst_seek_bar.cpp
        DEPENDS halo_app halo_appplugin halo_ui halo_uiplugin halo_player)

    # The volume slider's scale before the mixer's session exists.
    halo_add_test(tst_app_volume
        SOURCES app/tst_app_volume.cpp
        DEPENDS halo_app halo_player)

    # A card in the video's place, and a next episode that cannot play.
    halo_add_test(tst_app_playback_session
        SOURCES app/tst_playback_session.cpp
        DEPENDS halo_app halo_appplugin halo_player)
    target_include_directories(tst_app_playback_session PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core)
    if(HALO_MPV_LIBRARY)
        set_property(TEST tst_mpv_player tst_ui_seek_bar tst_app_volume tst_app_playback_session
            APPEND PROPERTY
            ENVIRONMENT "HALO_LIBMPV=${HALO_MPV_LIBRARY}")
    endif()
endif()

halo_add_test(tst_sleep_inhibitor
    SOURCES instance/tst_sleep_inhibitor.cpp
    DEPENDS halo_platform_process)
if(LINUX)
    # A stand-in screen saver service on the session bus.
    target_link_libraries(tst_sleep_inhibitor PRIVATE Qt6::DBus)
endif()

# A separate process that the crash recorder test lets fault.
add_executable(crash_probe process/crash_probe.cpp)
target_link_libraries(crash_probe PRIVATE halo_platform_process Qt6::Core)
target_compile_features(crash_probe PRIVATE cxx_std_23)

halo_add_test(tst_crash_recorder
    SOURCES process/tst_crash_recorder.cpp
    DEPENDS Qt6::Core)
add_dependencies(tst_crash_recorder crash_probe)
target_compile_definitions(tst_crash_recorder PRIVATE
    HALO_CRASH_PROBE="$<TARGET_FILE:crash_probe>")

halo_add_test(tst_instance
    SOURCES instance/tst_instance.cpp
    DEPENDS halo_platform_instance)

halo_add_test(tst_keyring_protector
    SOURCES protect/tst_keyring_protector.cpp
    DEPENDS halo_platform_protect)

halo_add_test(tst_repaint_relay GUI
    SOURCES video/tst_repaint_relay.cpp
    DEPENDS halo_video)

halo_add_test(tst_app_window GUI
    SOURCES window/tst_app_window.cpp
    DEPENDS halo_window)

halo_add_test(tst_app_theme GUI
    SOURCES app/tst_theme.cpp
    DEPENDS halo_app halo_appplugin)

halo_add_test(tst_window_picture
    SOURCES app/tst_window_picture.cpp
    DEPENDS halo_app)

halo_add_test(tst_app_area_scale GUI
    SOURCES app/tst_area_scale.cpp
    DEPENDS halo_app)

halo_add_test(tst_app_account_picture
    SOURCES app/tst_account_picture.cpp
    DEPENDS halo_app)
target_include_directories(tst_app_account_picture PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core)

halo_add_test(tst_app_local_pictures GUI
    SOURCES app/tst_local_pictures.cpp
    DEPENDS halo_app)

halo_add_test(tst_app_sidecar_pictures
    SOURCES app/tst_sidecar_pictures.cpp
    DEPENDS halo_app)

halo_add_test(tst_app_sheet_subject
    SOURCES app/tst_sheet_subject.cpp
    DEPENDS halo_app)

# The update flow as the interface sees it, over a scripted updater.
halo_add_test(tst_app_update_controller
    SOURCES app/tst_update_controller.cpp
    DEPENDS halo_app)

# Asking about the retired Halo app, and clearing up after its uninstall.
halo_add_test(tst_app_old_app_notice
    SOURCES app/tst_old_app_notice.cpp
    DEPENDS halo_app)

# Removing what the retired Halo app left behind, on real folders.
halo_add_test(tst_old_app_data
    SOURCES update/tst_old_app_data.cpp
    DEPENDS halo_platform_update)

# The menu entry a Linux AppImage writes for itself, on real folders.
halo_add_test(tst_appimage_entry
    SOURCES update/tst_appimage_entry.cpp
    DEPENDS halo_platform_update)

if(WIN32)
    # The steps the real window takes into and out of fullscreen. Not GUI:
    # it needs the real Windows platform, so it skips itself unless
    # HALO_DESKTOP_TESTS=1 allows it to show a window on the desktop.
    halo_add_test(tst_app_window_win
        SOURCES window/tst_app_window_win.cpp
        DEPENDS halo_window)

    # Which uninstall entry is the retired Halo app's (Windows paths).
    halo_add_test(tst_old_install
        SOURCES update/tst_old_install.cpp
        DEPENDS halo_platform_update)

    # The registration of `halo:` links, in a registry folder of its own.
    halo_add_test(tst_link_scheme
        SOURCES update/tst_link_scheme.cpp
        DEPENDS halo_platform_update)
endif()

halo_add_test(tst_app_navigator
    SOURCES app/tst_navigator.cpp
    DEPENDS halo_app)

# Links from other apps: read, waited for, followed and played.
halo_add_test(tst_app_link_opener
    SOURCES app/tst_link_opener.cpp
    DEPENDS halo_app halo_appplugin)
target_include_directories(tst_app_link_opener PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core)

halo_add_test(tst_app_initial_window_size
    SOURCES app/tst_initial_window_size.cpp
    DEPENDS halo_app)

halo_add_test(tst_app_pixel_snap
    SOURCES app/tst_pixel_snap.cpp
    DEPENDS halo_app)

halo_add_test(tst_app_sign_in_controller
    SOURCES app/tst_sign_in_controller.cpp
    DEPENDS halo_app halo_appplugin)
target_include_directories(tst_app_sign_in_controller PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core)

# The account's data goes in step with the session.
halo_add_test(tst_app_data
    SOURCES app/tst_app_data.cpp
    DEPENDS halo_app halo_appplugin)
target_include_directories(tst_app_data PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core)

# The counter of plays, a plan that is used up, and the account's screens.
halo_add_test(tst_app_playback_rules
    SOURCES app/tst_playback_rules.cpp
    DEPENDS halo_app halo_appplugin)
target_include_directories(tst_app_playback_rules PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core)

# Where Home's featured titles come from.
halo_add_test(tst_app_home_model
    SOURCES app/tst_home_model.cpp
    DEPENDS halo_app halo_appplugin)
target_include_directories(tst_app_home_model PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core)

# Downloads are listed and playable on a start without the network.
halo_add_test(tst_app_offline_downloads
    SOURCES app/tst_offline_downloads.cpp
    DEPENDS halo_app halo_appplugin)
target_include_directories(tst_app_offline_downloads PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core)

halo_add_test(tst_app_search_model
    SOURCES app/tst_search_model.cpp
    DEPENDS halo_app halo_appplugin)
target_include_directories(tst_app_search_model PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core)

halo_add_test(tst_app_entry_list
    SOURCES app/tst_entry_list.cpp
    DEPENDS halo_app halo_appplugin)

halo_add_test(tst_app_icons GUI
    SOURCES app/tst_icons.cpp
    DEPENDS halo_app halo_ui halo_uiplugin)

# The shared controls and components, against the Tauri client's sizes.
halo_add_test(tst_ui_metrics GUI
    SOURCES ui/tst_metrics.cpp
    DEPENDS halo_app halo_appplugin halo_ui halo_uiplugin)

halo_add_test(tst_ui_shelf GUI
    SOURCES ui/tst_shelf.cpp
    DEPENDS halo_app halo_appplugin halo_ui halo_uiplugin)

halo_add_test(tst_ui_glass GUI
    SOURCES ui/tst_glass.cpp
    DEPENDS halo_app halo_appplugin halo_ui halo_uiplugin)

# Long grids build only the cards near the view.
halo_add_test(tst_ui_near_slot GUI
    SOURCES ui/tst_near_slot.cpp
    DEPENDS halo_app halo_appplugin halo_ui halo_uiplugin)

# A fill-width grid shares the whole row, also after a resize.
halo_add_test(tst_ui_fill_grid GUI
    SOURCES ui/tst_fill_grid.cpp
    DEPENDS halo_app halo_appplugin halo_ui halo_uiplugin)

# Card hover waits for a scroll to settle.
halo_add_test(tst_ui_scroll_hover GUI
    SOURCES ui/tst_scroll_hover.cpp
    DEPENDS halo_app halo_appplugin halo_ui halo_uiplugin)

# A text field gives up the focus when the window is pressed outside it.
halo_add_test(tst_ui_text_focus GUI
    SOURCES ui/tst_text_focus.cpp
    DEPENDS halo_app halo_appplugin)

halo_add_test(tst_ui_context_menu GUI
    SOURCES ui/tst_context_menu.cpp
    DEPENDS halo_app halo_appplugin halo_ui halo_uiplugin)

halo_add_test(tst_ui_featured_hero GUI
    SOURCES ui/tst_featured_hero.cpp
    DEPENDS halo_app halo_appplugin halo_ui halo_uiplugin)
target_include_directories(tst_ui_featured_hero PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core)

# Tests of the local sign-in add-ons, when they are present.
foreach(_pair IN LISTS HALO_LOCAL_ADDON_TESTS)
    string(REPLACE "=" ";" _parts "${_pair}")
    list(GET _parts 0 _name)
    list(GET _parts 1 _file)
    halo_add_test(${_name} SOURCES ${_file} DEPENDS halo_core)
    # They share the fakes of the public core tests.
    target_include_directories(${_name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core)
endforeach()

# qmllint over every QML module, failing on any warning (see .qmllint.ini).
add_test(NAME qmllint
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target all_qmllint)
