import QtQuick
import Halo.App
import Halo.Ui

// An error notice: a critical-tinted bar with a status glyph, a bold title
// and a message that wrap as one line of text, an optional row of the bar's
// own buttons, and an optional close button.
Item {
    id: root

    required property string title
    property string message: ""
    /// Shows the close button; pressing it emits `closeRequested`.
    property bool closable: false
    /// Buttons for the row under the text.
    default property alias actions: actionRow.data

    signal closeRequested()

    implicitWidth: 480
    implicitHeight: Math.max(48, textColumn.implicitHeight + 28)

    Surface {
        anchors.fill: parent
        fill: HaloTheme.palette.criticalBackground
        stroke: HaloTheme.palette.cardStroke
    }

    Rectangle {
        id: glyph

        x: 16
        y: 16
        width: 16
        height: 16
        radius: 8
        color: HaloTheme.palette.critical

        Icon {
            anchors.centerIn: parent
            name: "close"
            size: 10
            color: HaloTheme.palette.onAccent
        }
    }

    Column {
        id: textColumn

        anchors.left: glyph.right
        anchors.leftMargin: 14
        anchors.right: closeButton.visible ? closeButton.left : parent.right
        anchors.rightMargin: closeButton.visible ? 5 : 16
        y: 14
        spacing: 12

        Label {
            width: parent.width
            wrapMode: Text.Wrap
            textFormat: Text.StyledText
            font.pixelSize: 14
            lineHeight: 20
            lineHeightMode: Text.FixedHeight
            text: "<b>" + root.title.replace(/&/g, "&amp;").replace(/</g, "&lt;") + "</b>"
                  + (root.message.length > 0
                     ? "&nbsp;&nbsp;&nbsp;"
                       + root.message.replace(/&/g, "&amp;").replace(/</g, "&lt;")
                     : "")
        }

        Flow {
            id: actionRow

            width: parent.width
            spacing: 8
            visible: children.length > 0
        }
    }

    IconButton {
        id: closeButton

        anchors.right: parent.right
        anchors.rightMargin: 5
        y: 5
        visible: root.closable
        controlSize: 38
        bare: true
        iconName: "close"
        onClicked: root.closeRequested()
    }
}
