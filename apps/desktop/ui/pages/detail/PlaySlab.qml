import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The title page's main button (`.dh-play`): a slab of the page's ink with
// the play glyph and its label, a little larger on hover and smaller when
// pressed. `small` is the compact bar's size.
T.AbstractButton {
    id: root

    required property DetailPalette colors
    property bool small: false

    implicitHeight: small ? 36 : 46
    implicitWidth: row.implicitWidth + (small ? 36 : 52)
    focusPolicy: Qt.TabFocus
    Accessible.name: root.text

    scale: root.down ? 0.97 : (root.hovered ? 1.02 : 1)
    Behavior on scale {
        NumberAnimation { duration: 120 }
    }

    background: Rectangle {
        radius: root.small ? 9 : 10
        color: root.down ? root.colors.playPressed : (root.hovered ? root.colors.playHover : root.colors.ink)

        Behavior on color {
            ColorAnimation { duration: 120 }
        }

        Rectangle {
            anchors.fill: parent
            anchors.margins: -5
            radius: parent.radius + 5
            visible: root.visualFocus
            color: "transparent"
            border.width: PixelAlign.grid.pixels(2)
            PixelAlign.enabled: true
            border.color: root.colors.focus
        }
    }

    contentItem: Item {
        Row {
            id: row

            anchors.centerIn: parent
            spacing: 10

            Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: "play"
                size: root.small ? 14 : 16
                color: root.colors.inkInverse
            }

            AppText {
                anchors.verticalCenter: parent.verticalCenter
                text: root.text
                color: root.colors.inkInverse
                font.family: HaloTheme.sansFamily
                font.pixelSize: root.small ? 14 : 15
                font.weight: Font.DemiBold
                textFormat: Text.PlainText
                PixelAlign.enabled: true
                PixelAlign.baseline: true
            }
        }
    }
}
