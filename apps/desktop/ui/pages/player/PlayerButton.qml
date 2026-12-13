import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A button of the control row, 40 px by default: its glyph alone until the
// pointer comes, when a faint white fill shows; round or with soft corners.
// Its name shows as a tooltip.
T.AbstractButton {
    id: control

    property string iconName: ""
    property real iconSize: 16
    property bool round: true
    /// Shown as a tooltip and read out as the button's name.
    property string tip: ""

    implicitWidth: 40
    implicitHeight: 40
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    Accessible.name: control.tip

    background: Rectangle {
        radius: control.round ? height / 2 : 8
        color: Qt.rgba(1, 1, 1, control.down ? 0.16 : (control.hovered ? 0.1 : 0))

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
