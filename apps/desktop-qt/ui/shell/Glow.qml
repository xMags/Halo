import QtQuick
import QtQuick.Shapes

// One of the soft ambient glows behind the shell: an ellipse filling this
// item, `color` at its centre and nothing at its edge.
Item {
    id: root

    required property color color

    Shape {
        // A circle as wide as the item, squashed to its height: the
        // gradient has one radius, so the ellipse is made by scaling.
        width: root.width
        height: root.width
        transform: Scale {
            yScale: root.width > 0 ? root.height / root.width : 1
        }

        ShapePath {
            strokeColor: "transparent"
            fillGradient: RadialGradient {
                centerX: root.width / 2
                centerY: root.width / 2
                focalX: centerX
                focalY: centerY
                centerRadius: root.width / 2

                GradientStop {
                    position: 0
                    color: root.color
                }
                GradientStop {
                    position: 1
                    color: Qt.rgba(root.color.r, root.color.g, root.color.b, 0)
                }
            }

            PathRectangle {
                width: root.width
                height: root.width
            }
        }
    }
}
