import QtQuick
import QtQuick.Window
import Halo.App

// The Halo mark: an H whose crossbar is a tilted ring. The H takes the
// theme's accent fill and the ring the primary ink.
Image {
    id: root

    property real size: 24
    property color accent: HaloTheme.palette.accentFill
    property color ink: HaloTheme.palette.textPrimary

    width: root.size
    height: root.size
    sourceSize: Qt.size(Math.round(root.size * Screen.devicePixelRatio),
                        Math.round(root.size * Screen.devicePixelRatio))
    source: "image://halo-icons/mark?accent=" + encodeURIComponent(root.accent.toString())
            + "&ink=" + encodeURIComponent(root.ink.toString())
}
