import QtQuick
import QtQuick.Window
import Halo.App

// One glyph of the app's icon set, drawn in a theme colour.
//   Icon { name: "home" }
//   Icon { set: "player"; name: "pause"; size: 20; color: "white" }
Image {
    id: root

    /// The glyph: a file name under `icons/<set>/`, without `.svg`.
    required property string name
    /// `fluent` for the shared glyphs, `player` for the player's own set.
    property string set: "fluent"
    property color color: HaloTheme.palette.textPrimary
    /// Side of the square glyph box.
    property real size: 16

    width: root.size
    height: root.size
    // Rendered at the screen's real pixel size, so it is sharp at any scale.
    sourceSize: Qt.size(Math.round(root.size * Screen.devicePixelRatio),
                        Math.round(root.size * Screen.devicePixelRatio))
    source: "image://halo-icons/" + root.set + "/" + root.name
            + "?color=" + encodeURIComponent(root.color.toString())
}
