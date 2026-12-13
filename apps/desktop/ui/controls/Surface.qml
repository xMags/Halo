import QtQuick
import Halo.App

// A filled, stroked, rounded box whose fill stops at the inside of its
// stroke, so a translucent stroke blends with what is behind the box and not
// with the box's own fill. Every control outline in the app is drawn this way.
Item {
    id: root

    property color fill: "transparent"
    property color stroke: "transparent"
    property real strokeWidth: 1
    property real radius: 4

    Rectangle {
        anchors.fill: parent
        anchors.margins: root.stroke.a > 0 ? root.strokeWidth : 0
        radius: Math.max(0, root.radius - (root.stroke.a > 0 ? root.strokeWidth : 0))
        color: root.fill
    }

    Rectangle {
        anchors.fill: parent
        radius: root.radius
        color: "transparent"
        border.color: root.stroke
        border.width: PixelAlign.grid.pixels(root.strokeWidth)
        PixelAlign.enabled: true
        visible: root.stroke.a > 0
    }
}
