# All QML. No C++ lives here: types come from Halo.App.
file(GLOB _halo_icon_files RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS
    icons/fluent/*.svg icons/player/*.svg)

qt_add_library(halo_ui STATIC)
qt_add_qml_module(halo_ui
    URI Halo.Ui
    VERSION 1.0
    DEPENDENCIES Halo.App
    QML_FILES
        Main.qml
        components/HaloMark.qml
        components/Icon.qml
    RESOURCES
        ${_halo_icon_files}
        assets/stripe-dark.png
        assets/stripe-light.png
)
target_link_libraries(halo_ui PRIVATE halo_appplugin)
