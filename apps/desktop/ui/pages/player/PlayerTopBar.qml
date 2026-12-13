import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The player's top row: a round way back, then what is playing on one line:
// the show, then an episode's tag in mono and its name. A film's title stands
// alone.
Row {
    id: root

    property string heading: ""
    /// `S1 E2` or similar; empty for a film.
    property string episodeTag: ""
    /// The episode's own name, when it has one apart from the show's.
    property string episodeName: ""
    property bool canGoBack: true

    signal backRequested()

    spacing: 14

    T.AbstractButton {
        id: back

        anchors.verticalCenter: parent.verticalCenter
        visible: root.canGoBack
        width: 36
        height: 36
        hoverEnabled: true
        focusPolicy: Qt.TabFocus
        Accessible.name: qsTr("Back")
        onClicked: root.backRequested()

        background: Rectangle {
            radius: height / 2
            color: back.hovered ? Qt.rgba(40 / 255, 40 / 255, 46 / 255, 0.7)
                                : Qt.rgba(20 / 255, 20 / 255, 24 / 255, 0.5)
            border.width: PixelAlign.grid.pixels(1)
            PixelAlign.enabled: true
            border.color: Qt.rgba(1, 1, 1, 0.12)

            FocusRing {
                controlRadius: height / 2
                visible: back.visualFocus
            }
        }

        contentItem: Item {
            Icon {
                anchors.centerIn: parent
                set: "player"
                name: "back"
                size: 16
                color: "#ffffff"
            }
        }

        ToolTip {
            visible: back.hovered
            text: qsTr("Back")
        }
    }

    // On one line: the show, then the episode's tag and name, quieter.
    Item {
        id: line

        readonly property real room: Math.max(0, root.width - (back.visible ? back.width + root.spacing : 0))

        anchors.verticalCenter: parent.verticalCenter
        width: room
        height: heading.implicitHeight
        visible: root.heading.length > 0

        AppText {
            id: heading

            width: Math.min(implicitWidth, line.room * 0.6)
            elide: Text.ElideRight
            text: root.heading
            textFormat: Text.PlainText
            color: "#ffffff"
            font.family: HaloTheme.sansFamily
            font.pixelSize: 20
            font.weight: Font.DemiBold
        }

        AppText {
            id: tag

            x: heading.width + 12
            anchors.baseline: heading.baseline
            visible: root.episodeTag.length > 0
            text: root.episodeTag
            textFormat: Text.PlainText
            color: Qt.rgba(1, 1, 1, 0.66)
            font.family: HaloTheme.monoFamily
            font.pixelSize: 13
            font.weight: Font.DemiBold
            font.letterSpacing: 0.78
        }

        AppText {
            readonly property real start: tag.visible ? tag.x + tag.implicitWidth : heading.width

            x: start + (tag.visible ? 4 : 12)
            anchors.baseline: heading.baseline
            width: Math.max(0, line.room - x)
            visible: root.episodeName.length > 0
            elide: Text.ElideRight
            text: (tag.visible ? "· " : "") + root.episodeName
            textFormat: Text.PlainText
            color: Qt.rgba(1, 1, 1, 0.66)
            font.family: HaloTheme.sansFamily
            font.pixelSize: 14
        }
    }
}
