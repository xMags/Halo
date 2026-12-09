import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A horizontal slider: a 4 px track, accent up to the thumb's centre, and an
// 18 px thumb holding an accent dot that grows on hover and shrinks while
// dragged.
T.Slider {
    id: control

    implicitWidth: 200
    implicitHeight: 32
    hoverEnabled: true

    background: Item {
        x: control.leftPadding
        y: control.topPadding + (control.availableHeight - height) / 2
        width: control.availableWidth
        height: 4

        Rectangle {
            anchors.fill: parent
            radius: 2
            color: HaloTheme.palette.controlStrongStroke
        }

        Rectangle {
            width: 9 + (parent.width - 18) * control.visualPosition
            height: parent.height
            radius: 2
            color: HaloTheme.palette.accentFill
        }
    }

    handle: Item {
        x: control.leftPadding + (control.availableWidth - width) * control.visualPosition
        y: control.topPadding + (control.availableHeight - height) / 2
        width: 18
        height: 18

        Surface {
            anchors.fill: parent
            radius: 9
            fill: HaloTheme.palette.controlSolidFill
            stroke: HaloTheme.palette.controlStroke
        }

        Rectangle {
            anchors.centerIn: parent
            width: control.pressed ? 8.52 : (control.hovered ? 14 : 10.32)
            height: width
            radius: width / 2
            color: HaloTheme.palette.accentFill

            Behavior on width {
                NumberAnimation {
                    duration: 80
                    easing.type: Easing.OutQuad
                }
            }
        }

        Rectangle {
            anchors.fill: parent
            anchors.margins: -2
            radius: width / 2
            color: "transparent"
            border.width: PixelAlign.grid.pixels(2)
            PixelAlign.enabled: true
            border.color: HaloTheme.palette.textPrimary
            visible: control.visualFocus
        }
    }
}
