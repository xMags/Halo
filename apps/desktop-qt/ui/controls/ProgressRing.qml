import QtQuick
import QtQuick.Shapes
import Halo.App

// The indeterminate busy ring: an accent arc that stretches and catches up
// while the whole ring turns.
Item {
    id: root

    property real size: 32
    property color color: HaloTheme.palette.accent

    implicitWidth: size
    implicitHeight: size

    Shape {
        id: ring

        // Drawn on a 48-unit square, as the source artwork is.
        width: 48
        height: 48
        anchors.centerIn: parent
        scale: root.size / 48
        preferredRendererType: Shape.CurveRenderer

        // The arc on the artwork's own terms: a dash of `dash` units
        // starting `shift` units round a circle 132 units long.
        property real dash: 1
        property real shift: 0

        ShapePath {
            strokeColor: root.color
            strokeWidth: 4
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap

            PathAngleArc {
                centerX: 24
                centerY: 24
                radiusX: 21
                radiusY: 21
                startAngle: ring.shift / 132 * 360 - 90
                // The path ends where it began, so a dash running past that point is cut.
                sweepAngle: Math.min(ring.dash, 132 - ring.shift) / 132 * 360
            }
        }

        RotationAnimator on rotation {
            from: 0
            to: 360
            duration: 1400
            loops: Animation.Infinite
            running: root.visible
        }

        // The dash grows to about two thirds of the circle while it starts
        // to travel, then travels the rest of the way round at that length.
        SequentialAnimation {
            loops: Animation.Infinite
            running: root.visible

            ParallelAnimation {
                NumberAnimation {
                    target: ring
                    property: "dash"
                    from: 1
                    to: 90
                    duration: 700
                    easing.type: Easing.InOutQuad
                }
                NumberAnimation {
                    target: ring
                    property: "shift"
                    from: 0
                    to: 30
                    duration: 700
                    easing.type: Easing.InOutQuad
                }
            }
            NumberAnimation {
                target: ring
                property: "shift"
                from: 30
                to: 131
                duration: 700
                easing.type: Easing.InOutQuad
            }
        }
    }
}
