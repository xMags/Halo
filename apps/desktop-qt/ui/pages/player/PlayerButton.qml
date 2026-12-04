import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A 36 px button of the transport row: round for the ten-second steps,
// square for the picture's fit and fullscreen. A faint white fill that
// brightens under the pointer; its name shows as a tooltip.
T.AbstractButton {
    id: control

    property string iconName: ""
    property real iconSize: 16
    property bool round: true
    /// Shown as a tooltip and read out as the button's name.
    property string tip: ""

    implicitWidth: 36
    implicitHeight: 36
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    Accessible.name: control.tip

    background: Rectangle {
        radius: control.round ? height / 2 : 6
        color: Qt.rgba(1, 1, 1, control.down ? 0.24 : (control.hovered ? 0.18 : 0.1))

        Behavior on color {
            ColorAnimation {
                duration: 100
            }
        }

        FocusRing {
            controlRadius: parent.radius
            visible: control.visualFocus
        }
    }

    contentItem: Item {
        Icon {
            anchors.centerIn: parent
            set: "player"
            name: control.iconName
            size: control.iconSize
            color: "#ffffff"
        }
    }

    ToolTip {
        visible: control.hovered && control.tip.length > 0
        text: control.tip
    }
}
