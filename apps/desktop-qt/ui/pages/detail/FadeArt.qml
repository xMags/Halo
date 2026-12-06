import QtQuick
import QtQuick.Window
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
    /// The picture is drawn by `shaders/rounded_picture.frag`, straight from
    /// its own pixels; elsewhere it is rounded through `RoundedClip`'s layer.
    readonly property bool exactCorners: Qt.platform.os === "windows"
    readonly property real pixelRatio: Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1
    /// The frame in device pixels, which the picture is cut and averaged to
    /// (`image://art`), so it lands on the screen one to one.
    readonly property int deviceWidth: Math.max(1, Math.round(width * pixelRatio))
    readonly property int deviceHeight: Math.max(1, Math.round(height * pixelRatio))

    RoundedClip {
        anchors.fill: parent
        radius: 12
        // On whole device pixels, as the picture is.
        PixelAlign.enabled: true
        smooth: root.zoom !== 1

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

            // With exact corners, only the texture the shader below draws.
            visible: !root.exactCorners
            anchors.fill: parent
            source: root.source.length > 0 && root.width > 0
                    ? "image://art/" + root.deviceWidth + "x" + root.deviceHeight + "/"
                      + encodeURIComponent(Artwork.cardUrl(root.source, root.deviceWidth))
                    : ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            // Filtered only while zoomed; at rest it is the frame's pixels.
            smooth: root.zoom !== 1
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

    // The picture with its corners rounded in one pass from its own pixels;
    // see `exactCorners`.
    ShaderEffect {
        anchors.fill: parent
        visible: root.exactCorners && picture.shown
        PixelAlign.enabled: true
        opacity: picture.opacity

        property variant source: picture
        property size frame: Qt.size(width, height)
        property real radius: 12
        property real pixelRatio: root.pixelRatio
        property real zoom: picture.scale
        // On whole pixels, untilted: its sides need no soft edge.
        property real edge: 0
        /// What `PreserveAspectCrop` would show of a picture of another size
        /// still up while the frame-sized one decodes; all of it after.
        property vector4d crop: {
            const pictureAspect = Math.max(1, picture.implicitWidth) / Math.max(1, picture.implicitHeight)
            const frameAspect = Math.max(1, width) / Math.max(1, height)
            if (pictureAspect > frameAspect) {
                const share = frameAspect / pictureAspect
                return Qt.vector4d((1 - share) / 2, 0, share, 1)
            }
            const share = pictureAspect / frameAspect
            return Qt.vector4d(0, (1 - share) / 2, 1, share)
        }

        fragmentShader: "qrc:/qt/qml/Halo/Ui/shaders/rounded_picture.frag.qsb"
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
