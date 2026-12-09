import QtQuick
import Halo.App

// The keyboard focus outline: 2 px of accent, 2 px clear of the control.
// Fill the control with it and bind `visible` to the control's `visualFocus`.
Rectangle {
    id: root

    /// Corner radius of the control it surrounds.
    property real controlRadius: 4

    anchors.fill: parent
    anchors.margins: -4
    radius: root.controlRadius + 4
    color: "transparent"
    border.width: PixelAlign.grid.pixels(2)
    PixelAlign.enabled: true
    border.color: HaloTheme.palette.accent
}
