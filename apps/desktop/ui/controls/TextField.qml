import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A single-line text box: a strong bottom edge at rest and, focused, a
// darker fill with a 2 px accent underline drawn inside the box.
T.TextField {
    id: control

    /// 32, or 36 for the larger box.
    property int controlHeight: 32

    implicitWidth: 200
    implicitHeight: controlHeight
    leftPadding: controlHeight === 36 ? 11 : 10
    rightPadding: leftPadding
    verticalAlignment: TextInput.AlignVCenter
    hoverEnabled: true
    selectByMouse: true

    color: HaloTheme.palette.textPrimary
    selectionColor: HaloTheme.palette.accentFill
    selectedTextColor: HaloTheme.palette.onAccent
    placeholderTextColor: activeFocus ? HaloTheme.palette.placeholderTextFocused
                                      : HaloTheme.palette.placeholderText
    font.family: HaloTheme.sansFamily
    font.pixelSize: controlHeight === 36 ? 16 : 15

    Label {
        anchors.fill: parent
        anchors.leftMargin: control.leftPadding
        anchors.rightMargin: control.rightPadding
        verticalAlignment: Text.AlignVCenter
        visible: control.text.length === 0 && control.preeditText.length === 0
        text: control.placeholderText
        color: control.placeholderTextColor
        font: control.font
        elide: Text.ElideRight
    }

    background: Item {
        Surface {
            anchors.fill: parent
            fill: control.activeFocus ? HaloTheme.palette.textFieldActiveFill
                                      : (control.hovered ? HaloTheme.palette.controlHover
                                                         : HaloTheme.palette.controlFill)
            stroke: HaloTheme.palette.controlStroke
        }

        // The bottom edge follows the box's rounded corners: it is the
        // bottom slice of a second outline.
        Item {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: control.activeFocus ? 2 : 1
            clip: true

            Rectangle {
                width: parent.width
                height: control.height
                anchors.bottom: parent.bottom
                radius: 4
                color: "transparent"
                border.width: PixelAlign.grid.pixels(control.activeFocus ? 2 : 1)
                PixelAlign.enabled: true
                border.color: control.activeFocus ? HaloTheme.palette.accentFill
                                                  : HaloTheme.palette.controlStrongStroke
            }
        }
    }
}
