import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A button of the control row that opens a menu: its glyph, and beside it
// what is chosen now (the subtitle's language, the speed). Lit while its
// menu is open.
T.AbstractButton {
    id: root

    property string iconName: ""
    /// What is chosen now; the button is its glyph alone when empty.
    property string label: ""
    /// Its menu is open.
    property bool on: false
    /// Its name, read out and shown as a tooltip with the choice.
    property string tip: ""

    implicitHeight: 40
    implicitWidth: leftPadding + glyph.width + (valueLabel.visible ? 8 + valueLabel.width : 0) + rightPadding
    leftPadding: 10
    rightPadding: valueLabel.visible ? 12 : 10
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    Accessible.name: root.label.length > 0 ? root.tip + ": " + root.label : root.tip

    background: Rectangle {
        radius: 8
        color: root.on ? Qt.rgba(96 / 255, 205 / 255, 1, 0.18)
                       : Qt.rgba(1, 1, 1, root.down ? 0.16 : (root.hovered ? 0.1 : 0))

        Behavior on color {
            ColorAnimation {
                duration: 100
            }
        }

        FocusRing {
            controlRadius: 8
            visible: root.visualFocus
        }
    }

    contentItem: Item {
        Icon {
            id: glyph

            anchors.verticalCenter: parent.verticalCenter
            set: "player"
            name: root.iconName
            size: 18
            color: "#ffffff"
        }

        AppText {
            id: valueLabel

            x: glyph.width + 8
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, 160)
            elide: Text.ElideRight
            visible: root.label.length > 0
            text: root.label
            textFormat: Text.PlainText
            color: Qt.rgba(1, 1, 1, 0.88)
            font.family: HaloTheme.sansFamily
            font.pixelSize: 13
            font.weight: Font.Medium
            PixelAlign.enabled: true
            PixelAlign.baseline: true
        }
    }

    ToolTip {
        visible: root.hovered && !root.on && root.tip.length > 0
        text: root.tip
    }
}
