import QtQuick
import Halo.App
import QtQuick.Templates as T
import Halo.Ui

// A small accent text link of the sign-in card.
T.AbstractButton {
    id: control

    property color ink: "#60cdff"
    property string iconName: ""

    implicitWidth: row.implicitWidth + 16
    implicitHeight: 26
    hoverEnabled: true

    contentItem: Item {
        Row {
            id: row

            anchors.centerIn: parent
            spacing: 6

            Icon {
                anchors.verticalCenter: parent.verticalCenter
                visible: control.iconName.length > 0
                name: control.iconName.length > 0 ? control.iconName : "add"
                size: 12
                color: control.ink
            }

            Label {
                anchors.verticalCenter: parent.verticalCenter
                text: control.text
                font.pixelSize: 13
                color: control.ink
                PixelAlign.enabled: true
                PixelAlign.baseline: true
            }
        }
    }

    background: Rectangle {
        radius: 4
        color: control.hovered ? "#0fffffff" : "transparent"

        FocusRing {
            controlRadius: 4
            visible: control.visualFocus
        }
    }
}
