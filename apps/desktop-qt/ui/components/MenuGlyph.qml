pragma ComponentBehavior: Bound

import QtQuick
import Halo.App

// The menu (hamburger) glyph, drawn as three bars of exactly one device
// pixel on whole device pixels. The icon font's version has strokes of
// 1.25 device pixels at 125%, which no hinting can place, so each bar lit
// two rows with a different split per bar and the three read unevenly. The
// bars sit where the font's glyph has them: rows 3, 8 and 13 of its 16,
// from 1 to 15 across.
Item {
    id: root

    property color color: HaloTheme.palette.textPrimary
    /// The glyph's size in logical pixels, as an `Icon`'s.
    property real size: 16

    readonly property real ratio: PixelAlign.hairline > 0 ? 1 / PixelAlign.hairline : 1
    // The box in whole device pixels, so the bars inside need no stretch.
    readonly property int devicePixels: Math.round(size * ratio)

    /// Device pixel `unit` of 16 along the box, rounded.
    function at(unit) {
        return Math.round(devicePixels * unit / 16) / ratio
    }

    implicitWidth: devicePixels / ratio
    implicitHeight: devicePixels / ratio
    PixelAlign.enabled: true

    Repeater {
        model: [3, 8, 13]

        Rectangle {
            required property int modelData

            x: root.at(1)
            y: root.at(modelData)
            width: root.at(15) - root.at(1)
            height: PixelAlign.hairline
            color: root.color
        }
    }
}
