pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// The interface window: frameless and see-through, kept exactly over the
// window mpv paints. Whatever is not drawn here shows the video beneath.
Window {
    id: root

    required property MpvPlayer player
    required property WindowPair windowFrame
    required property ThemeContext theme
    required property Navigator navigator
    /// Shows the control gallery, inside the shell, instead of the app.
    property bool gallery: false

    /// Set once the first page is in place. The application keeps both
    /// windows hidden until then, so the window never appears empty.
    property bool pageReady: false

    readonly property bool titleBarShown: windowFrame.drawsTitleBar && !windowFrame.fullscreen
    readonly property int titleBarHeight: HaloTheme.titleBarHeight

    // On the window, so popups, which inherit from their window and not from
    // the item that owns them, are themed too.
    HaloTheme.context: root.theme

    // Shown and placed by the window pair, never by itself.
    visible: false
    color: "transparent"
    title: "Halo Preview"

    Component.onCompleted: pageReady = true

    // The Stage 0 player: what the app shows until the real pages exist.
    Item {
        anchors.fill: parent
        visible: !root.gallery
        enabled: visible
        // Dark in both themes, as the player is.
        HaloTheme.scheme: HaloTheme.Dark

        PrototypePlayer {
            anchors.fill: parent
            player: root.player
            windowFrame: root.windowFrame
            titleBarShown: root.titleBarShown
        }

        // Opaque: mpv keeps the picture clear of the bar with its top margin.
        Rectangle {
            width: parent.width
            height: root.titleBarHeight
            visible: root.titleBarShown
            color: HaloTheme.palette.window

            TitleBar {
                anchors.fill: parent
                windowFrame: root.windowFrame
            }
        }
    }

    Loader {
        objectName: "shellLoader"
        anchors.fill: parent
        active: root.gallery
        sourceComponent: Shell {
            objectName: "shell"
            navigator: root.navigator
            windowFrame: root.windowFrame
            titleBarShown: root.titleBarShown

            Gallery {
                anchors.fill: parent
                navigator: root.navigator
                dialogs: dialogs
                contextMenu: contextMenu
            }
        }
    }

    ContextMenu {
        id: contextMenu

        objectName: "contextMenu"
    }

    // Under the title bar, so the window buttons work while a dialog is open.
    DialogHost {
        id: dialogs

        objectName: "dialogs"
        anchors.fill: parent
        anchors.topMargin: root.titleBarShown ? root.titleBarHeight : 0
        z: 50
    }
}
