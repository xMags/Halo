halo_add_test(tst_core_error
    SOURCES core/tst_error.cpp
    DEPENDS halo_core)

halo_add_test(tst_player_video_margin
    SOURCES player/tst_video_margin.cpp
    DEPENDS halo_player)

halo_add_test(tst_window_pair GUI
    SOURCES window/tst_window_pair.cpp
    DEPENDS halo_window)

# qmllint over every QML module, failing on any warning (see .qmllint.ini).
add_test(NAME qmllint
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target all_qmllint)
