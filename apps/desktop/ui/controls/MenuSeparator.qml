import QtQuick
import Halo.App

// The hairline between groups of menu rows. It spans the menu's full width,
// through the menu's own 4 px padding.
Item {
    implicitHeight: 9
    implicitWidth: 1

    Rectangle {
        x: -4
        y: 4
        width: parent.width + 8
        height: PixelAlign.hairline
        PixelAlign.enabled: true
        color: HaloTheme.palette.divider
    }
}
