import QtQuick
import Halo.App
import QtQuick.Templates as T
import Halo.Ui

// A 46 px button of the sign-in card: the accent one that carries the
// action, or a quiet outlined one.
T.AbstractButton {
    id: control

    property bool primary: true
    property string iconName: ""

    implicitHeight: 46
    implicitWidth: 200
    hoverEnabled: true
    opacity: enabled ? 1 : 0.5

    // Centred, so a button stretched across the card keeps its label in the middle.
    contentItem: Item {
        implicitWidth: row.implicitWidth
        implicitHeight: row.implicitHeight

        Row {
            id: row

            anchors.centerIn: parent
            spacing: 9

            Icon {
                anchors.verticalCenter: parent.verticalCenter
                visible: control.iconName.length > 0
                name: control.iconName.length > 0 ? control.iconName : "add"
                size: 15
                color: control.primary ? "#00131d" : "#ffffff"
            }

            Label {
                anchors.verticalCenter: parent.verticalCenter
                text: control.text
                // On the accent fill, from its outlines: ClearType's coloured
                // edges turn olive on the blue and read as grain.
                renderType: control.primary ? Text.CurveRendering : Text.NativeRendering
                font.pixelSize: 15
                font.weight: Font.DemiBold
                color: control.primary ? "#00131d" : "#ffffff"
            }
        }
    }

    background: Rectangle {
        radius: 10
        border.width: PixelAlign.pixels(control.primary ? 0 : 1)
        PixelAlign.enabled: true
        border.color: "#1affffff"
        gradient: control.primary ? primaryFill : null
        color: control.primary ? "transparent" : (control.hovered ? "#17ffffff" : "#0dffffff")

        Gradient {
            id: primaryFill

            GradientStop {
                position: 0
                color: control.hovered && control.enabled ? "#7ad6ff" : "#6fd2ff"
            }
            GradientStop {
                position: 1
                color: control.hovered && control.enabled ? "#46c0ff" : "#3db6f5"
            }
        }

        FocusRing {
            anchors.margins: -4
            controlRadius: 10
            visible: control.visualFocus
        }
    }
}
