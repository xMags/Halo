import QtQuick
import Halo.App

// The soft shadow that raises a piece of artwork off the page: a close,
// faint contact shadow and a wide one set low. Fill it over the art's own
// rectangle and declare it before the art; it draws 60 px beyond on every
// side.
//
// One nine-slice image (`assets/card-shadow.png`, drawn by
// `scripts/card-shadow.py`) rather than a blur effect per card: a shelf
// holds dozens of cards, and a blur would give each its own offscreen layer.
Item {
    id: root

    BorderImage {
        anchors.fill: parent
        anchors.margins: -60
        source: "../assets/card-shadow.png"
        border.left: 99
        border.right: 99
        border.top: 99
        border.bottom: 99
        horizontalTileMode: BorderImage.Stretch
        verticalTileMode: BorderImage.Stretch
        // Drawn in a neutral ink at full strength: a dark page needs all of
        // it to show, a light one a little less.
        opacity: HaloTheme.dark ? 1 : 0.85
        smooth: true
    }
}
