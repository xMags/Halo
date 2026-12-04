import QtQuick
import Halo.App
import Halo.Ui

// Art that fades in over a shimmer once it has loaded, instead of popping
// (`FadeArt` in DetailPanels.tsx); a picture that fails leaves the fallback
// text underneath.
Item {
    id: root

    required property DetailPalette colors
    property string source: ""
    property string fallback: ""
    /// Drawn larger in the fallback, as the cast card's initials are.
    property real fallbackSize: 13
    property real zoom: 1
    readonly property bool loading: picture.status === Image.Loading
    readonly property bool failed: source.length === 0 || picture.status === Image.Error

    RoundedClip {
        anchors.fill: parent
        radius: 12

        Rectangle {
            anchors.fill: parent
            color: root.colors.art
        }

        // While loading, a light band sweeps across.
        Rectangle {
            id: shimmer

            visible: root.loading
            width: parent.width * 0.4
            height: parent.height
            x: -width
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: "transparent" }
                GradientStop { position: 0.5; color: root.colors.inkAt(root.colors.light ? 0 : 0.06) }
                GradientStop { position: 1; color: "transparent" }
            }

            NumberAnimation on x {
                running: shimmer.visible
                loops: Animation.Infinite
                from: -shimmer.width
                to: shimmer.parent.width
                duration: 1400
            }
        }

        AppText {
            anchors.fill: parent
            anchors.margins: 10
            visible: root.failed && root.fallback.length > 0
            text: root.fallback
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.Wrap
            elide: Text.ElideRight
            color: root.colors.ink45
            font.family: root.fallbackSize > 20 ? HaloTheme.displayFamily : HaloTheme.sansFamily
            font.pixelSize: root.fallbackSize
            font.weight: root.fallbackSize > 20 ? Font.DemiBold : Font.Normal
            textFormat: Text.PlainText
        }

        Image {
            id: picture

            /// A picture of `source` is on screen.
            property bool shown: false

            anchors.fill: parent
            source: root.source.length > 0 ? Artwork.cardUrl(root.source) : ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            sourceSize.width: Math.max(1, Math.ceil(root.width * 2))
            // A new size decodes again; the old picture stays up meanwhile,
            // and the fade runs only for a new picture.
            retainWhileLoading: true
            onSourceChanged: shown = false
            onStatusChanged: if (status === Image.Ready) shown = true
            opacity: shown ? 1 : 0
            scale: root.zoom

            Behavior on opacity {
                NumberAnimation { duration: 400 }
            }
            Behavior on scale {
                NumberAnimation { duration: 250 }
            }
        }
    }

    // The faint inset ring.
    Rectangle {
        anchors.fill: parent
        radius: 12
        color: "transparent"
        border.width: PixelAlign.pixels(1)
        PixelAlign.enabled: true
        border.color: root.colors.artRing
    }
}
