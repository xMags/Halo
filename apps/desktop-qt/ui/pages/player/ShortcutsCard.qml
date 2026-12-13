pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The player's keys, on a card over a dimmed picture: opened from the
// keyboard button or with `?`, closed by a click outside it or Escape.
Item {
    id: root

    property Item backdrop: null
    /// The step the arrow keys skip, from Settings.
    property int seekStep: 10
    property int shortStep: 3

    signal closeRequested()

    readonly property var keys: [
        { what: qsTr("Play or pause"), key: qsTr("Space") },
        { what: qsTr("Skip %1 seconds").arg(root.seekStep), key: "← →" },
        { what: qsTr("Skip %1 seconds").arg(root.shortStep), key: qsTr("Shift") + " ← →" },
        { what: qsTr("Volume"), key: "↑ ↓" },
        { what: qsTr("Mute"), key: "M" },
        { what: qsTr("Full screen"), key: "F" },
        { what: qsTr("Fill the window"), key: "Z" },
        { what: qsTr("These keys"), key: "?" },
        { what: qsTr("Close a menu, then leave full screen"), key: qsTr("Esc") }
    ]

    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(0, 0, 0, 0.5)
    }

    MouseArea {
        anchors.fill: parent
        onClicked: root.closeRequested()
    }

    Item {
        anchors.centerIn: parent
        width: 420
        height: column.implicitHeight + 40

        Glass {
            anchors.fill: parent
            radius: 16
            backdrop: root.backdrop
            blurRadius: 28
            ground: "black"
            fill: Qt.rgba(18 / 255, 19 / 255, 24 / 255, 0.9)
            edge: Qt.rgba(1, 1, 1, 0.12)
            shine: Qt.rgba(1, 1, 1, 0.06)
            tinted: true
        }

        // Clicks on the card stay on it.
        MouseArea {
            anchors.fill: parent
        }

        Column {
            id: column

            x: 22
            y: 18
            width: parent.width - 44
            spacing: 10

            Item {
                width: parent.width
                height: 32

                AppText {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Keyboard shortcuts")
                    textFormat: Text.PlainText
                    color: "#ffffff"
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                }

                PlayerButton {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 32
                    height: 32
                    round: false
                    iconName: "x"
                    iconSize: 12
                    tip: qsTr("Close")
                    onClicked: root.closeRequested()
                }
            }

            Repeater {
                model: root.keys

                Item {
                    id: keyRow

                    required property var modelData

                    width: column.width
                    height: 26

                    AppText {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - keyCap.width - 12
                        elide: Text.ElideRight
                        text: keyRow.modelData.what
                        textFormat: Text.PlainText
                        color: Qt.rgba(1, 1, 1, 0.82)
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 14
                    }

                    Rectangle {
                        id: keyCap

                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        width: capLabel.implicitWidth + 16
                        height: 24
                        radius: 5
                        color: Qt.rgba(1, 1, 1, 0.08)
                        border.width: PixelAlign.grid.pixels(1)
                        PixelAlign.enabled: true
                        border.color: Qt.rgba(1, 1, 1, 0.14)

                        AppText {
                            id: capLabel

                            anchors.centerIn: parent
                            text: keyRow.modelData.key
                            textFormat: Text.PlainText
                            color: "#ffffff"
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                    }
                }
            }
        }
    }
}
