# Shared settings for the app's own targets. Third-party code is built with
# its own flags and never passes through here.

function(halo_apply_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /WX)
    else()
        # -Wmaybe-uninitialized is off: GCC 15 reports it falsely when a
        # std::expected holding a struct is moved through std::optional or
        # std::function (the "uninitialised" members are set at declaration).
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror
                                                 -Wno-maybe-uninitialized)
    endif()
endfunction()

# A static library whose headers are reached through its own folder only, so
# an include of something the library does not link fails to compile.
#   halo_add_library(<name> SOURCES <files...> [QT <Qt modules...>]
#                    [DEPENDS <targets...>] [INCLUDE_ROOT <dir>])
# INCLUDE_ROOT defaults to the folder of the calling CMakeLists.txt.
function(halo_add_library name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "INCLUDE_ROOT" "SOURCES;QT;DEPENDS")
    if(NOT arg_INCLUDE_ROOT)
        set(arg_INCLUDE_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
    endif()
    qt_add_library(${name} STATIC ${arg_SOURCES})
    target_include_directories(${name} PUBLIC ${arg_INCLUDE_ROOT})
    foreach(module IN LISTS arg_QT)
        target_link_libraries(${name} PUBLIC Qt6::${module})
    endforeach()
    if(arg_DEPENDS)
        target_link_libraries(${name} PUBLIC ${arg_DEPENDS})
    endif()
    halo_apply_warnings(${name})
endfunction()

# A Qt Test executable registered with ctest.
#   halo_add_test(<name> SOURCES <files...> DEPENDS <targets...> [GUI])
function(halo_add_test name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "GUI" "" "SOURCES;DEPENDS")
    qt_add_executable(${name} ${arg_SOURCES})
    target_link_libraries(${name} PRIVATE Qt6::Test ${arg_DEPENDS})
    halo_apply_warnings(${name})
    if(MSVC)
        # With a static Qt every test carries Qt's debug information: a
        # FASTLINK PDB refers to the object files instead of copying it, so
        # tests link faster and take a fraction of the disk. Tests never
        # leave the build machine, so the PDB need not stand on its own. The
        # incremental-link database (.ilk) would hold a copy of Qt per test.
        target_link_options(${name} PRIVATE
            "$<$<CONFIG:Debug,RelWithDebInfo>:/DEBUG:FASTLINK;/INCREMENTAL:NO>")
    endif()
    add_test(NAME ${name} COMMAND ${name})
    if(arg_GUI)
        # No test may put a window on the desktop of whoever runs the checks.
        set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        # A static Qt links only the platform's own plugin into an executable;
        # without this one the test cannot start, and Qt says so in a dialog
        # that waits for a click.
        get_target_property(_halo_qt_gui_type Qt6::Gui TYPE)
        if(_halo_qt_gui_type STREQUAL "STATIC_LIBRARY")
            qt_import_plugins(${name} INCLUDE Qt6::QOffscreenIntegrationPlugin)
        endif()
    endif()
    if(WIN32)
        set_property(TEST ${name} APPEND PROPERTY
            ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${QT6_INSTALL_PREFIX}/bin")
    endif()
endfunction()
