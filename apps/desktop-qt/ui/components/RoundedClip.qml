pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects

// Clips its children to a rounded rectangle, which plain `clip` cannot do.
// It draws through an offscreen layer, so use it for art, not for text that
// should stay sharp while it animates.
Item {
    id: root

    property real radius: 8
    default property alias content: holder.data

    Item {
        id: holder

        anchors.fill: parent
        layer.enabled: true
        // Filtered only when drawn at another size, as under a hover zoom;
        // at its own size, the nearest pixel is the exact one.
        layer.smooth: root.smooth
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: mask
            // Together these make the mask's alpha the picture's opacity, so
            // the corners keep the mask's own antialiasing.
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1
        }
    }

    Rectangle {
        id: mask

        anchors.fill: parent
        radius: root.radius
        visible: false
        layer.enabled: true
    }
}
