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
        controls/Button.qml
        controls/ComboBox.qml
        controls/ContextMenu.qml
        controls/DialogHost.qml
        controls/FlyoutSurface.qml
        controls/FocusRing.qml
        controls/IconButton.qml
        controls/InfoBar.qml
        controls/Kicker.qml
        controls/Label.qml
        controls/LinkButton.qml
        controls/Menu.qml
        controls/MenuItem.qml
        controls/MenuSeparator.qml
        controls/MonoLabel.qml
        controls/ProgressBar.qml
        controls/ProgressRing.qml
        controls/SearchBox.qml
        controls/Segmented.qml
        controls/SelectorBar.qml
        controls/Skeleton.qml
        controls/Slider.qml
        controls/Spinner.qml
        controls/Surface.qml
        controls/TextField.qml
        controls/Toggle.qml
        pages/gallery/Gallery.qml
        pages/gallery/GallerySection.qml
        pages/player/PrototypePlayer.qml
    RESOURCES
        ${_halo_icon_files}
        assets/stripe-dark.png
        assets/stripe-light.png
)
target_link_libraries(halo_ui PRIVATE halo_appplugin)
