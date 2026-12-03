# All QML. No C++ lives here: types come from Halo.App.
qt_add_library(halo_ui STATIC)
qt_add_qml_module(halo_ui
    URI Halo.Ui
    VERSION 1.0
    DEPENDENCIES Halo.App
    QML_FILES
        Main.qml
)
target_link_libraries(halo_ui PRIVATE halo_appplugin)
