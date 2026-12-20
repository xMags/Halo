import QtQuick
import Halo.App
import Halo.Ui

// An add-on's logo on its plate: a dark tile that reads in both themes. A
// square logo fills the tile; a wide or tall one sits inside it at 82%, as
// most are transparent marks drawn for a dark ground; an add-on without a
// logo, or one that does not load, shows the add-ons glyph.
Item {
    id: root

    /// The add-on's own logo address; empty for the glyph.
    property string source: ""
    property real radius: 20

    // Both are kept from the logo's first load, not bound to its status:
    // switching to or from the crop mode makes Image load the picture again,
    // and a status bound here would go back to Loading, flip the mode back
    // and reload, over and over.
    property bool loaded: false
    // Square within 15%: filled to the corners, cropped by the plate.
    property bool square: false

    implicitWidth: 92
    implicitHeight: 92

    onSourceChanged: {
        root.loaded = false
        root.square = false
    }

    Rectangle {
        anchors.fill: parent
        radius: root.radius
        // The same ink in both themes: logos are drawn for a dark ground.
        color: "#1c1b2b"
    }

    RoundedClip {
        anchors.fill: parent
        radius: root.radius
        visible: root.loaded

        Image {
            id: logo

            anchors.centerIn: parent
            width: root.square ? parent.width : parent.width * 0.82
            height: root.square ? parent.height : parent.height * 0.82
            source: root.source
            fillMode: root.square ? Image.PreserveAspectCrop : Image.PreserveAspectFit
            asynchronous: true
            // Decoded near its largest drawn size (the detail page's 132 px
            // plate at 200%), not at whatever size the add-on serves.
            sourceSize.width: 264
            sourceSize.height: 264
            smooth: true
            mipmap: true

            onStatusChanged: {
                if (status === Image.Ready) {
                    // Only the first load decides: the crop mode's reload
                    // is the same picture.
                    if (!root.loaded)
                        root.square = implicitHeight > 0
                                      && Math.abs(implicitWidth / implicitHeight - 1) < 0.15
                    root.loaded = true
                    return
                }
                if (status === Image.Error || status === Image.Null) {
                    root.loaded = false
                    root.square = false
                }
            }
        }
    }

    Icon {
        anchors.centerIn: parent
        visible: !root.loaded
        set: "halo"
        name: "addonsActive"
        size: Math.round(root.width * 0.44)
        color: "#eceef2"
    }

    // A hairline, so a dark plate keeps its edge on a dark page.
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        color: "transparent"
        border.width: PixelAlign.grid.pixels(1)
        border.color: HaloTheme.palette.cardStroke
        PixelAlign.enabled: true
    }
}
