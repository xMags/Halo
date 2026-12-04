import QtQuick
import Halo.App
import Halo.Ui

// The frame every signed-in page sits in: the window's ground with two
// ambient glows, the title bar, the navigation pane and, beside it, the
// content host the pages are laid out in. Pages go in as children and fill
// the content host.
Item {
    id: root

    required property Navigator navigator
    required property AppWindow windowFrame
    /// Whether the app draws the title bar (it does not in fullscreen, or
    /// where the system draws one).
    property bool titleBarShown: true
    property alias navOpen: nav.open
    /// The pane's toggle was pressed; the owner decides and keeps the state.
    signal navToggleRequested()
    /// The navigation pane, for the owner to feed its account and shortcuts.
    readonly property alias nav: nav
    /// The sizes that follow the content column's width.
    readonly property Breakpoints breakpoints: Breakpoints {
        width: host.width
    }
    default property alias pages: host.data

    Rectangle {
        anchors.fill: parent
        color: HaloTheme.palette.window
    }

    Item {
        anchors.fill: parent
        clip: true

        Glow {
            x: -280
            y: -340
            width: 760
            height: 520
            color: HaloTheme.palette.glowPrimary
        }

        Glow {
            x: parent.width - 720 + 160
            y: -350
            width: 720
            height: 500
            color: HaloTheme.palette.glowSecondary
        }
    }

    TitleBar {
        id: titleBar

        width: parent.width
        visible: root.titleBarShown
        windowFrame: root.windowFrame
    }

    NavRail {
        id: nav

        anchors.top: titleBar.visible ? titleBar.bottom : parent.top
        anchors.bottom: parent.bottom
        width: implicitWidth
        navigator: root.navigator
        onToggleRequested: root.navToggleRequested()
    }

    // Two layers, each a fill with a hairline along its top and left and a
    // rounded top-left corner: the pane's own content area, and inside it
    // the page surface. The fills stack, which is why the page surface is a
    // shade lighter than one layer alone would be.
    Item {
        anchors.left: nav.right
        anchors.right: parent.right
        anchors.top: nav.top
        anchors.bottom: parent.bottom
        clip: true

        // Wider and taller than the area, so only the top and left of each
        // outline are in view.
        Rectangle {
            width: parent.width + 16
            height: parent.height + 16
            radius: 8
            color: HaloTheme.palette.navContentLayer
            border.width: PixelAlign.pixels(1)
            PixelAlign.enabled: true
            border.color: HaloTheme.palette.navContentStroke
        }

        Rectangle {
            x: 1
            y: 1
            width: parent.width + 16
            height: parent.height + 16
            radius: 7
            color: HaloTheme.palette.contentLayer
            border.width: PixelAlign.pixels(1)
            PixelAlign.enabled: true
            border.color: HaloTheme.palette.cardStroke
        }

        Item {
            id: host

            objectName: "contentHost"
            x: 2
            y: 2
            width: parent.width - 2
            height: parent.height - 2
            clip: true
        }
    }
}
