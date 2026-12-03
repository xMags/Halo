import QtQuick
import QtQuick.Effects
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

    clip: true

    // Draws a picture the way CSS `background: <x> <y> / cover` does.
    component CoverImage: Item {
        id: cover

        property string source: ""
        /// Where the overflow is cut: 0.5 centres, 0.2 keeps the top fifth.
        property real alignY: 0.5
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

    // Sharp across the top, settling in: from 1.06 and 40% to rest.
    Item {
        id: top

        width: root.width
        height: root.artHeight
        visible: false
        layer.enabled: true

        CoverImage {
            id: art

            anchors.fill: parent
            source: root.source
            alignY: 0.2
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
            anchors.fill: parent
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: root.colors.groundAt(root.colors.scrim0) }
                GradientStop { position: 0.34; color: root.colors.groundAt(root.colors.scrim34) }
                GradientStop { position: 0.62; color: root.colors.groundAt(root.colors.scrim62) }
                GradientStop { position: 1; color: root.colors.groundAt(root.colors.scrim100) }
            }
        }
    }

    // Opaque to 66% of the art's height, then fading out by its bottom.
    Rectangle {
        id: fade

        width: top.width
        height: top.height
        visible: false
        layer.enabled: true
        gradient: Gradient {
            GradientStop { position: 0; color: "black" }
            GradientStop { position: 0.66; color: "black" }
            GradientStop { position: 1; color: "transparent" }
        }
    }

    MultiEffect {
        width: top.width
        height: top.height
        source: top
        maskEnabled: true
        maskSource: fade
        // Together these make the mask's alpha the art's opacity.
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1
    }
}
