pragma ComponentBehavior: Bound

import QtQuick
import Halo.App

// The rounded corners and the outline of a window whose frame the app draws
// (`AppWindow.drawsFrame`). Over everything the window shows, popups and
// their dimming included, so nothing reaches past the corners. The window
// must have an alpha channel and a transparent ground.
Item {
    id: root

    /// The corners' radius, in logical pixels.
    property real radius: 12
    property color outline: HaloTheme.palette.windowBorder

    component Corner: ShaderEffect {
        /// The arc's centre inside this square, in logical pixels.
        required property point centre
        readonly property real radius: root.radius
        readonly property real pixelRatio: Screen.devicePixelRatio
        readonly property color edgeColor: root.outline

        width: radius
        height: radius
        // Its output replaces the scene: transparency past the arc.
        blending: false
        fragmentShader: "qrc:/qt/qml/Halo/Ui/shaders/window_corner.frag.qsb"
    }

    Corner {
        x: 0
        y: 0
        centre: Qt.point(root.radius, root.radius)
    }

    Corner {
        x: root.width - width
        y: 0
        centre: Qt.point(0, root.radius)
    }

    Corner {
        x: 0
        y: root.height - height
        centre: Qt.point(root.radius, 0)
    }

    Corner {
        x: root.width - width
        y: root.height - height
        centre: Qt.point(0, 0)
    }

    // The outline, one pixel inside the edge, following the corners.
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        color: "transparent"
        border.width: 1
        border.color: root.outline
        antialiasing: true
    }
}
