pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import Halo.App

// The raised surface menus, drop-down lists and dialogs sit on: a stroked,
// rounded box with a soft shadow under it.
Item {
    id: root

    property color fill: HaloTheme.palette.sheetSurface
    property real radius: 8
    /// How far the shadow falls below the box.
    property real shadowOffset: 8
    /// 0 to 1: how far the shadow spreads.
    property real shadowBlur: 0.5
    property real shadowOpacity: 0.3

    Surface {
        anchors.fill: parent
        radius: root.radius
        fill: root.fill
        stroke: HaloTheme.palette.cardStroke
        layer.enabled: true
        layer.effect: MultiEffect {
            autoPaddingEnabled: true
            shadowEnabled: true
            shadowColor: "#000000"
            shadowOpacity: root.shadowOpacity
            shadowBlur: root.shadowBlur
            shadowVerticalOffset: root.shadowOffset
            blurMax: 48
        }
    }
}
