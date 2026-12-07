import QtQuick
import QtQuick.Effects
import QtQuick.Window
import Halo.App

// The title's art pinned behind the page (detail.css "Backdrop"): blurred and
// dimmed across the whole page, and sharp across the top, fading into the
// blur below and darkest behind the text column. The page scrolls over it,
// so every panel below the hero is frosted glass over the title's colours.
Item {
    id: root

    required property DetailPalette colors
    property string source: ""
    /// The sharp art's height: the hero's (74% of the page, 480 to 780).
    property real artHeight: 480
    /// The sharp art is drawn by its shader (Windows, where shaders are
    /// built); elsewhere through a layer.
    readonly property bool exact: Qt.platform.os === "windows"
    readonly property real pixelRatio: Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1
    readonly property int deviceWidth: Math.max(1, Math.round(width * pixelRatio))
    readonly property int deviceHeight: Math.max(1, Math.round(artHeight * pixelRatio))

    clip: true

    // Draws a picture the way CSS `background: <x> <y> / cover` does.
    component CoverImage: Item {
        id: cover

        property string source: ""
        /// Where the overflow is cut: 0.5 centres, 0.2 keeps the top fifth.
        property real alignY: 0.5
        /// Decoded no wider than this, in pixels; 0 for the picture's own size.
        property int decodeWidth: 0
        readonly property bool ready: picture.status === Image.Ready

        clip: true

        Image {
            id: picture

            readonly property real scale: Math.max(cover.width / Math.max(1, implicitWidth),
                                                   cover.height / Math.max(1, implicitHeight))
            width: implicitWidth * scale
            height: implicitHeight * scale
            x: (cover.width - width) / 2
            y: (cover.height - height) * cover.alignY
            source: cover.source
            sourceSize.width: cover.decodeWidth
            asynchronous: true
            cache: true
            fillMode: Image.Stretch
        }
    }

    Rectangle {
        anchors.fill: parent
        color: root.colors.ground
    }

    // Blurred across the whole page, reaching past its edges so the blur has
    // no rim.
    CoverImage {
        id: blurSource

        x: -80
        y: -80
        width: root.width + 160
        height: root.height + 160
        source: root.source
        // Blurred at a sixth of the size: decoded at twice that, in steps of
        // 64 px so a resize does not decode it again for every pixel, not at
        // the picture's own size (a 4K backdrop is 33 MB decoded).
        decodeWidth: Math.ceil(width / 3 / 64) * 64
        visible: false
        layer.enabled: true
        // Blurred from a copy at a sixth of the size: CSS blur(60px) is a
        // far wider blur than the effect reaches at full size.
        layer.textureSize: Qt.size(Math.max(1, Math.round(width / 6)), Math.max(1, Math.round(height / 6)))
        layer.smooth: true
    }

    MultiEffect {
        anchors.fill: blurSource
        source: blurSource
        visible: blurSource.ready
        blurEnabled: true
        blurMax: 64
        blur: 1
        saturation: 0.3
    }

    Rectangle {
        anchors.fill: parent
        color: root.colors.backdropDim
    }

    // Sharp across the top, settling in: from 1.06 and 40% to rest. The art
    // is fetched at the band's device pixels, cut a fifth of the way down
    // (`image://art`), and drawn with its scrim and fade in one pass
    // (`shaders/backdrop.frag`), so at rest it is as sharp as the screen
    // allows; elsewhere the same items are masked through a layer.
    Item {
        id: top

        width: root.width
        height: root.artHeight
        visible: false
        layer.enabled: !root.exact

        Image {
            id: art

            readonly property bool ready: status === Image.Ready

            anchors.fill: parent
            visible: !root.exact
            source: root.source.length > 0
                    ? "image://art/" + root.deviceWidth + "x" + root.deviceHeight + ",20/"
                      + encodeURIComponent(root.source)
                    : ""
            asynchronous: true
            cache: true
            // A resized band decodes again, keeping the last picture up.
            retainWhileLoading: true
            // Exactly the band's pixels at rest: the nearest one is the
            // right one. Filtered while it settles from its zoom.
            smooth: !root.exact || scale !== 1
            transformOrigin: Item.Center
            opacity: 0.4
            scale: 1.06

            states: State {
                name: "settled"
                when: art.ready
                PropertyChanges {
                    art.opacity: 1
                    art.scale: 1
                }
            }
            transitions: Transition {
                to: "settled"
                NumberAnimation {
                    properties: "opacity,scale"
                    duration: 1600
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: [0.2, 0.8, 0.2, 1, 1, 1]
                }
            }
        }

        // Darkest behind the text column, lifting toward the art's open side.
        Rectangle {
            id: scrim

            anchors.fill: parent
            // A texture for the shader to draw over the art.
            layer.enabled: root.exact
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: root.colors.groundAt(root.colors.scrim0) }
                GradientStop { position: 0.34; color: root.colors.groundAt(root.colors.scrim34) }
                GradientStop { position: 0.62; color: root.colors.groundAt(root.colors.scrim62) }
                GradientStop { position: 1; color: root.colors.groundAt(root.colors.scrim100) }
            }
        }
    }

    ShaderEffect {
        width: top.width
        height: top.height
        visible: root.exact
        PixelAlign.enabled: true

        property variant pictureA: art
        property variant pictureB: art
        property variant scrim: scrim
        property size frame: Qt.size(width, height)
        property real radius: 0
        property real pixelRatio: root.pixelRatio
        // Opaque to 66% of the art's height, then fading out by its bottom.
        property real fadeFrom: 0.66
        property color base: "transparent"
        property real opacityA: art.ready ? art.opacity : 0
        property real opacityB: 0
        property real zoom: art.scale

        fragmentShader: "qrc:/qt/qml/Halo/Ui/shaders/backdrop.frag.qsb"
    }

    // Without the shader: opaque to 66% of the art's height, then fading out
    // by its bottom, masking the layer.
    Rectangle {
        id: fade

        width: top.width
        height: top.height
        visible: false
        layer.enabled: !root.exact
        gradient: Gradient {
            GradientStop { position: 0; color: "black" }
            GradientStop { position: 0.66; color: "black" }
            GradientStop { position: 1; color: "transparent" }
        }
    }

    MultiEffect {
        width: top.width
        height: top.height
        visible: !root.exact
        source: top
        maskEnabled: true
        maskSource: fade
        // Together these make the mask's alpha the art's opacity.
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1
    }
}
