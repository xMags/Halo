import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The player's top row: the way back, then what is playing. The show leads;
// an episode sits on its own line beneath it, its tag in mono first. A
// film's title is its only line.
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
        width: 34
        height: 34
        hoverEnabled: true
        focusPolicy: Qt.TabFocus
        Accessible.name: qsTr("Back")
        onClicked: root.backRequested()

        background: Rectangle {
            radius: 4
            color: back.hovered ? Qt.rgba(40 / 255, 40 / 255, 46 / 255, 0.7)
                                : Qt.rgba(20 / 255, 20 / 255, 24 / 255, 0.5)
            border.width: PixelAlign.grid.pixels(1)
            PixelAlign.enabled: true
            border.color: Qt.rgba(1, 1, 1, 0.12)

            FocusRing {
                controlRadius: 4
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

    Column {
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(0, root.width - (back.visible ? back.width + root.spacing : 0))
        spacing: 3
        visible: root.heading.length > 0

        AppText {
            width: Math.min(implicitWidth, parent.width)
            elide: Text.ElideRight
            text: root.heading
            textFormat: Text.PlainText
            color: "#ffffff"
            font.family: HaloTheme.sansFamily
            font.pixelSize: 20
            font.weight: Font.DemiBold
        }

        Row {
            visible: root.episodeName.length > 0 || root.episodeTag.length > 0
            width: parent.width
            spacing: 8

            AppText {
                id: tag

                anchors.baseline: name.baseline
                visible: root.episodeTag.length > 0
                text: root.episodeTag
                textFormat: Text.PlainText
                color: Qt.rgba(1, 1, 1, 0.58)
                font.family: HaloTheme.monoFamily
                font.pixelSize: 12
                font.weight: Font.DemiBold
                font.letterSpacing: 0.72
            }

            AppText {
                id: name

                width: Math.min(implicitWidth, parent.width - (tag.visible ? tag.width + parent.spacing : 0))
                elide: Text.ElideRight
                text: root.episodeName
                textFormat: Text.PlainText
                color: Qt.rgba(1, 1, 1, 0.78)
                font.family: HaloTheme.sansFamily
                font.pixelSize: 14
            }
        }
    }
}
