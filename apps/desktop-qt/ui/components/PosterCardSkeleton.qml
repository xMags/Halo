import QtQuick
import QtQuick.Window
import Halo.App
import Halo.Ui

// A poster card that has not arrived: the framed art slot and two pulsing
// lines where the title and meta line will be.
Item {
    id: root

    /// Shows the pulsing chip where the kind badge goes.
    property bool showBadge: false

    // Whole device pixels, as the width is (Shelf, FillGrid).
    readonly property real artHeight: Math.round(width * 1.5 * (Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1)) / (Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1)

    implicitWidth: 132
    implicitHeight: artHeight + 8 + 20 + 3 + 16

    Rectangle {
        width: parent.width
        height: root.artHeight
        radius: 8
        color: HaloTheme.palette.cardFill
        border.width: PixelAlign.pixels(1)
        PixelAlign.enabled: true
        border.color: HaloTheme.palette.cardStroke

        Skeleton {
            anchors.fill: parent
            anchors.margins: 1
            radius: 7
        }

        Skeleton {
            x: 8
            y: 8
            width: 44
            height: 18
            visible: root.showBadge
        }
    }

    Skeleton {
        y: root.artHeight + 8
        width: parent.width * 0.78
        height: 14
    }

    Skeleton {
        y: root.artHeight + 8 + 14 + 4
        width: parent.width * 0.42
        height: 12
    }
}
