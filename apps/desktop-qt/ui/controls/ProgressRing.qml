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

        property real sweep: 3
        property real offset: 0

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
                startAngle: ring.offset - 90
                sweepAngle: ring.sweep
            }
        }

        RotationAnimator on rotation {
            from: 0
            to: 360
            duration: 1400
            loops: Animation.Infinite
            running: root.visible
        }

        // The arc grows to about two thirds of the circle, then its tail
        // catches up with its head.
        SequentialAnimation {
            loops: Animation.Infinite
            running: root.visible

            NumberAnimation {
                target: ring
                property: "sweep"
                from: 3
                to: 245
                duration: 700
                easing.type: Easing.InOutQuad
            }
            ParallelAnimation {
                NumberAnimation {
                    target: ring
                    property: "offset"
                    from: 0
                    to: 275
                    duration: 700
                    easing.type: Easing.InOutQuad
                }
                NumberAnimation {
                    target: ring
                    property: "sweep"
                    from: 245
                    to: 3
                    duration: 700
                    easing.type: Easing.InOutQuad
                }
            }
            ScriptAction {
                script: ring.offset = 0
            }
        }
    }
}
