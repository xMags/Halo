import QtQuick
import QtQuick.Shapes
import Halo.App

// The small inline spinner: a 12 px ring with one accent quarter.
Item {
    id: root

    property real size: 12

    implicitWidth: size
    implicitHeight: size

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: "transparent"
        border.width: PixelAlign.grid.pixels(1.5)
        PixelAlign.enabled: true
        border.color: HaloTheme.palette.cardStroke
    }

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: HaloTheme.palette.accent
            strokeWidth: 1.5
            fillColor: "transparent"
            capStyle: ShapePath.FlatCap

            PathAngleArc {
                centerX: root.size / 2
                centerY: root.size / 2
                radiusX: root.size / 2 - 0.75
                radiusY: root.size / 2 - 0.75
                startAngle: -135
                sweepAngle: 90
            }
        }

        RotationAnimator on rotation {
            from: 0
            to: 360
            duration: 700
            loops: Animation.Infinite
            running: root.visible
        }
    }
}
