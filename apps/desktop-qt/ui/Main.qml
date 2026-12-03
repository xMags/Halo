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
    /// Shows the control gallery instead of the app.
    property bool gallery: false

    readonly property bool titleBarShown: windowFrame.drawsTitleBar && !windowFrame.fullscreen
    readonly property int titleBarHeight: HaloTheme.titleBarHeight

    // On the window, so popups, which inherit from their window and not from
    // the item that owns them, are themed too.
    HaloTheme.context: root.theme

    // Shown and placed by the window pair, never by itself.
    visible: false
    color: "transparent"
    title: "Halo Preview"

    Item {
        id: surface

        anchors.fill: parent

        PrototypePlayer {
            anchors.fill: parent
            visible: !root.gallery
            enabled: visible
            player: root.player
            windowFrame: root.windowFrame
            titleBarShown: root.titleBarShown
        }

        Loader {
            objectName: "galleryLoader"
            anchors.fill: parent
            anchors.topMargin: root.titleBarShown ? root.titleBarHeight : 0
            active: root.gallery
            sourceComponent: Gallery {}
        }
    }

    // App-drawn title bar, where the platform leaves that to the app. Opaque:
    // the picture is kept clear of it by mpv's top margin.
    Rectangle {
        id: titleBar
        visible: root.titleBarShown
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: root.titleBarHeight
        color: "#0a0c11"

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton
            onPressed: root.windowFrame.startMove()
            onDoubleClicked: root.windowFrame.toggleMaximized()
        }

        // The host's own top resize border lies under this window.
        MouseArea {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 4
            visible: !root.windowFrame.maximized
            cursorShape: Qt.SizeVerCursor
            onPressed: root.windowFrame.startResize(Qt.TopEdge)
        }

        Text {
            anchors.left: parent.left
            anchors.leftMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            color: "#c7cdd9"
            font.pixelSize: 12
            text: root.title
        }

        Row {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom

            component CaptionButton: Rectangle {
                id: captionButton
                property string glyph
                property color hoverColor: "#26ffffff"
                signal clicked()

                width: 46
                height: parent.height
                color: captionArea.containsMouse ? hoverColor : "transparent"

                Text {
                    anchors.centerIn: parent
                    color: "#f4f6fb"
                    font.pixelSize: 13
                    text: captionButton.glyph
                }

                MouseArea {
                    id: captionArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: captionButton.clicked()
                }
            }

            CaptionButton {
                glyph: "–"
                onClicked: root.windowFrame.minimize()
            }
            CaptionButton {
                glyph: root.windowFrame.maximized ? "❐" : "□"
                onClicked: root.windowFrame.toggleMaximized()
            }
            CaptionButton {
                glyph: "✕"
                hoverColor: "#c42b1c"
                onClicked: root.windowFrame.requestClose()
            }
        }
    }
}
