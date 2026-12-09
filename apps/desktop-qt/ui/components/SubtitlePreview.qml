pragma ComponentBehavior: Bound

import QtQuick
import Halo.App

// A caption drawn the way the subtitle appearance settings draw it: size
// scaled like the player's, an outline ringing the glyphs, and a drop shadow
// under them. The stage stays dark whatever the theme, as it stands in for a
// frame of video.
Rectangle {
    id: root

    /// The synced settings: percent, outline step (none, thin, normal, thick) and shadow.
    property int scalePercent: 100
    property int outlineStep: 2
    property bool shadow: true
    /// A font family, or empty for the default.
    property string family: ""
    property string sample: qsTr("The quick brown fox jumps over the lazy dog.")

    readonly property real outlineWidth: [0, 1, 1.5, 2.5][Math.max(0, Math.min(3, outlineStep))]
    readonly property real pixelSize: 20 * Math.max(50, Math.min(200, scalePercent)) / 100

    implicitWidth: 360
    implicitHeight: 96
    radius: 8
    color: "#10131A"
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

    Item {
        anchors.fill: parent
        anchors.bottomMargin: 12

        // The drop shadow, under everything.
        Caption {
            pixels: root.pixelSize
            fontFamily: root.resolvedFamily
            line: root.sample
            visible: root.shadow
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: 2
            anchors.horizontalCenterOffset: 2
            color: "#A6000000"
        }

        // Eight copies ring the glyphs as the outline.
        Repeater {
            model: root.outlineWidth > 0 ? [[-1, -1], [0, -1], [1, -1], [-1, 0], [1, 0], [-1, 1], [0, 1], [1, 1]] : []

            Caption {
                required property var modelData

                pixels: root.pixelSize
                fontFamily: root.resolvedFamily
                line: root.sample

                anchors.verticalCenter: parent.verticalCenter
                anchors.verticalCenterOffset: modelData[1] * root.outlineWidth
                anchors.horizontalCenterOffset: modelData[0] * root.outlineWidth
                color: "#F0000000"
            }
        }

        Caption {
            pixels: root.pixelSize
            fontFamily: root.resolvedFamily
            line: root.sample
            anchors.verticalCenter: parent.verticalCenter
            color: "#FFFFFF"
        }
    }
}
