import QtQuick
import Halo.App
import Halo.Ui

// The glass bar that takes over the top once the main button scrolls out of
// sight, so playback is never a scroll away (`.compact-bar`): the logo or
// name, the time left and a small main button, sliding down as it appears.
Item {
    id: root

    required property DetailPalette colors
    required property DetailModel model
    required property real gutter
    /// The page under the bar, which it frosts.
    property Item backdrop: null
    property bool shown: false

    signal openSources()

    height: 64
    clip: false

    Item {
        id: bar

        width: parent.width
        height: parent.height
        y: root.shown ? 0 : -height
        opacity: root.shown ? 1 : 0
        visible: opacity > 0
        enabled: root.shown

        Behavior on y {
            NumberAnimation {
                duration: 300
                easing.type: Easing.BezierSpline
                easing.bezierCurve: [0.2, 0.8, 0.2, 1, 1, 1]
            }
        }
        Behavior on opacity {
            NumberAnimation { duration: 300 }
        }

        Glass {
            anchors.fill: parent
            radius: 0
            backdrop: root.backdrop
            tracking: bar.y
            blurRadius: 24
            fill: root.colors.compactFill
            edge: "transparent"
            shine: "transparent"
            shadow: false
        }

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: root.colors.glassEdge
        }

        Image {
            id: logo

            readonly property bool shown: status === Image.Ready
            readonly property real fit: Math.min(220 / Math.max(1, implicitWidth), 28 / Math.max(1, implicitHeight))

            x: root.gutter + 38 + 16
            anchors.verticalCenter: parent.verticalCenter
            width: implicitWidth * fit
            height: implicitHeight * fit
            visible: shown
            source: root.model.title.logo || ""
            asynchronous: true
            mipmap: true
        }

        Text {
            x: root.gutter + 38 + 16
            anchors.verticalCenter: parent.verticalCenter
            width: timeLeft.x - x - 16
            visible: !logo.shown
            elide: Text.ElideRight
            text: root.model.title.name || ""
            color: root.colors.ink
            font.family: HaloTheme.sansFamily
            font.pixelSize: 16
            font.weight: Font.DemiBold
            textFormat: Text.PlainText
        }

        Text {
            id: timeLeft

            anchors.right: play.left
            anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            text: root.model.playTimeLeft
            color: root.colors.ink55
            font.family: HaloTheme.sansFamily
            font.pixelSize: 13
            textFormat: Text.PlainText
        }

        PlaySlab {
            id: play

            anchors.right: parent.right
            anchors.rightMargin: root.gutter
            anchors.verticalCenter: parent.verticalCenter
            small: true
            colors: root.colors
            text: root.model.playLabel
            focusPolicy: root.shown ? Qt.TabFocus : Qt.NoFocus
            onClicked: root.openSources()
        }
    }
}
