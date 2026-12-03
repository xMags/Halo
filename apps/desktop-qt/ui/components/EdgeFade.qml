pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects

// Fades the left and right edges of its children to nothing, so a strip cut
// off by its frame reads as "more this way". With both fades at zero it is
// a plain clipping frame and costs nothing extra.
Item {
    id: root

    /// Width of the fade at each side; 0 for a hard edge.
    property real fadeLeft: 0
    property real fadeRight: 0
    default property alias content: holder.data

    readonly property bool fading: fadeLeft > 0 || fadeRight > 0

    Item {
        id: holder

        anchors.fill: parent
        clip: true
        layer.enabled: root.fading
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: mask
            // Together these make the mask's alpha ramp the picture's own
            // opacity, from nothing to full; the defaults cut a hard edge.
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1
        }
    }

    Rectangle {
        id: mask

        anchors.fill: parent
        visible: false
        layer.enabled: root.fading
        gradient: Gradient {
            orientation: Gradient.Horizontal

            GradientStop {
                position: 0
                color: root.fadeLeft > 0 ? "transparent" : "black"
            }
            GradientStop {
                position: root.width > 0 ? Math.min(0.5, root.fadeLeft / root.width) : 0
                color: "black"
            }
            GradientStop {
                position: root.width > 0 ? Math.max(0.5, 1 - root.fadeRight / root.width) : 1
                color: "black"
            }
            GradientStop {
                position: 1
                color: root.fadeRight > 0 ? "transparent" : "black"
            }
        }
    }
}
