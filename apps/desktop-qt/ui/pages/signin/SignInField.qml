import QtQuick
import Halo.App
import Halo.Ui

// A labelled text box of the sign-in card: the label above, a 40 px box
// below, and a 2 px accent underline while it has focus.
Column {
    id: root

    property string label
    property alias text: input.text
    property string placeholder: ""
    property bool secret: false

    signal accepted()

    function focusField() {
        input.forceActiveFocus()
    }

    spacing: 6

    Label {
        text: root.label
        font.pixelSize: 13
        color: "#ccffffff"
    }

    Rectangle {
        width: parent.width
        height: 40
        radius: 8
        color: input.activeFocus ? "#b3080a0e" : "#0dffffff"
        border.width: PixelAlign.grid.pixels(1)
        PixelAlign.enabled: true
        border.color: "#1fffffff"

        // The bottom edge: stronger at rest, an accent line while focused.
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: 4
            anchors.rightMargin: 4
            height: input.activeFocus ? 2 : 1
            color: input.activeFocus ? "#4cc2ff" : "#6bffffff"
        }

        TextInput {
            id: input

            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            verticalAlignment: TextInput.AlignVCenter
            clip: true
            color: "#ffffff"
            selectionColor: "#4cc2ff"
            selectedTextColor: "#00131d"
            font.family: HaloTheme.sansFamily
            font.pixelSize: 14
            echoMode: root.secret ? TextInput.Password : TextInput.Normal
            passwordCharacter: "•"
            selectByMouse: true
            onAccepted: root.accepted()

            AppText {
                anchors.fill: parent
                verticalAlignment: Text.AlignVCenter
                visible: input.text.length === 0 && input.preeditText.length === 0
                text: root.placeholder
                color: "#6bffffff"
                font: input.font
                elide: Text.ElideRight
            }
        }
    }
}
