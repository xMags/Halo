pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import QtQuick.Templates as T
import Halo.Ui

// Two or more ways in, side by side across the sign-in card: a dark tray
// with the chosen one raised and its label in white.
Item {
    id: root

    required property list<string> labels
    property int currentIndex: 0

    signal activated(int index)

    implicitWidth: 320
    implicitHeight: 42

    Rectangle {
        anchors.fill: parent
        radius: 10
        color: "#4d000000"
        border.width: PixelAlign.grid.pixels(1)
        border.color: "#1affffff"
        PixelAlign.enabled: true
    }

    Row {
        id: row

        x: 4
        y: 4
        width: parent.width - 8
        height: parent.height - 8

        Repeater {
            model: root.labels

            T.AbstractButton {
                id: tab

                required property int index
                required property string modelData

                readonly property bool chosen: index === root.currentIndex

                width: row.width / root.labels.length
                height: row.height
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                Accessible.role: Accessible.PageTab
                Accessible.name: modelData
                Accessible.selected: chosen
                onClicked: root.activated(index)

                contentItem: Label {
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    text: tab.modelData
                    elide: Text.ElideRight
                    font.pixelSize: 14
                    font.weight: tab.chosen ? Font.DemiBold : Font.Normal
                    color: tab.chosen ? "#ffffff" : (tab.hovered ? "#ccffffff" : "#9effffff")
                    PixelAlign.enabled: true
                    PixelAlign.baseline: true
                }

                background: Rectangle {
                    radius: 7
                    color: tab.chosen ? "#1fffffff" : (tab.hovered ? "#0affffff" : "transparent")
                    border.width: PixelAlign.grid.pixels(tab.chosen ? 1 : 0)
                    border.color: "#1affffff"
                    PixelAlign.enabled: true

                    Behavior on color {
                        ColorAnimation { duration: 120 }
                    }

                    FocusRing {
                        anchors.margins: -3
                        controlRadius: 7
                        visible: tab.visualFocus
                    }
                }
            }
        }
    }
}
