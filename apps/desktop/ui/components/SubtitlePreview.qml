pragma ComponentBehavior: Bound

import QtQuick
import Halo.App

// A caption drawn the way the subtitle appearance settings draw it: size
// scaled like the player's, an outline ringing the glyphs, and a drop shadow
// under them. The stage stays dark whatever the theme, as it stands in for a
// frame of video. `framed` makes it one: a still (`assets/subtitle-preview.jpg`)
// fills the stage and the caption sits low on it, sized to the frame as the
// player sizes it.
Rectangle {
    id: root

    /// The synced settings: percent, outline step (none, thin, normal, thick) and shadow.
    property int scalePercent: 100
    property int outlineStep: 2
    property bool shadow: true
    /// A font family, or empty for the default.
    property string family: ""
    /// The text colour, a dark box behind the line, and how far the line is
    /// raised in percent of the frame's height (on a frame only).
    property color textColor: "#FFFFFF"
    property bool background: false
    property int raisePercent: 0
    property string sample: qsTr("The quick brown fox jumps over the lazy dog.")
    /// Draws the caption on a frame of video rather than the plain stage.
    property bool framed: false
    /// The caption at 100 %: on a frame, a share of its height as in the
    /// player; on the plain stage, a fixed size.
    readonly property real basePixels: framed ? Math.max(16, height * 0.072) : 20
    readonly property real pixelSize: basePixels * Math.max(50, Math.min(200, scalePercent)) / 100
    /// The outline and shadow grow with the caption, as the player's do.
    readonly property real strokeScale: pixelSize / 20
    readonly property real outlineWidth: [0, 1, 1.5, 2.5][Math.max(0, Math.min(3, outlineStep))] * strokeScale

    implicitWidth: 360
    implicitHeight: 96
    radius: 8
    color: framed ? "transparent" : "#10131A"
    border.width: PixelAlign.grid.pixels(1)
    PixelAlign.enabled: true
    border.color: HaloTheme.palette.cardStroke
    clip: true

    component Caption: AppText {
        required property real pixels
        required property string fontFamily
        required property string line

        anchors.horizontalCenter: parent.horizontalCenter
        width: parent.width - 24
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        // Synced percentages can fall between the slider's five-percent steps.
        font.pointSize: pixels * 72 / 96
        font.weight: Font.DemiBold
        font.family: fontFamily
        text: line
    }

    readonly property string resolvedFamily: family.length > 0 ? family : HaloTheme.displayFamily

    RoundedClip {
        anchors.fill: parent
        radius: root.radius
        visible: root.framed

        Image {
            anchors.fill: parent
            source: root.framed ? "../assets/subtitle-preview.jpg" : ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            smooth: true
            mipmap: true
        }
    }

    Item {
        id: captionArea

        anchors.fill: parent
        anchors.bottomMargin: root.framed ? Math.round(root.height * (0.08 + root.raisePercent / 100)) : 12

        // The box behind the line, as the player's is: the text's own size,
        // a little wider than tall.
        Rectangle {
            visible: root.background
            anchors.centerIn: mainCaption
            width: mainCaption.contentWidth + mainCaption.pixels * 0.6
            height: mainCaption.contentHeight + mainCaption.pixels * 0.2
            color: "#B3000000"
        }

        // The drop shadow, under everything.
        Caption {
            pixels: root.pixelSize
            fontFamily: root.resolvedFamily
            line: root.sample
            visible: root.shadow
            anchors.verticalCenter: root.framed ? undefined : parent.verticalCenter
            anchors.bottom: root.framed ? parent.bottom : undefined
            anchors.verticalCenterOffset: 2 * root.strokeScale
            anchors.bottomMargin: -2 * root.strokeScale
            anchors.horizontalCenterOffset: 2 * root.strokeScale
            color: "#A6000000"
        }

        // Eight copies ring the glyphs as the outline.
        Repeater {
            model: root.outlineWidth > 0 ? [[-1, -1], [0, -1], [1, -1], [-1, 0], [1, 0], [-1, 1], [0, 1], [1, 1]] : []

            // Placed by the area's id: a Repeater makes each copy before it
            // gives it a parent, so `parent` is still null when these first run.
            Caption {
                required property var modelData

                pixels: root.pixelSize
                fontFamily: root.resolvedFamily
                line: root.sample

                anchors.horizontalCenter: captionArea.horizontalCenter
                width: captionArea.width - 24
                anchors.verticalCenter: root.framed ? undefined : captionArea.verticalCenter
                anchors.bottom: root.framed ? captionArea.bottom : undefined
                anchors.verticalCenterOffset: modelData[1] * root.outlineWidth
                anchors.bottomMargin: -modelData[1] * root.outlineWidth
                anchors.horizontalCenterOffset: modelData[0] * root.outlineWidth
                color: "#F0000000"
            }
        }

        Caption {
            id: mainCaption

            pixels: root.pixelSize
            fontFamily: root.resolvedFamily
            line: root.sample
            anchors.verticalCenter: root.framed ? undefined : parent.verticalCenter
            anchors.bottom: root.framed ? parent.bottom : undefined
            color: root.textColor
        }
    }
}
