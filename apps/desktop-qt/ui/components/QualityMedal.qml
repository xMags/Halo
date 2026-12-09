import QtQuick
import QtQuick.Effects
import Halo.App

// A quality as a medal: gold for 4K, silver for Full HD, bronze for HD and
// a plain badge below that. The resolution sits on a dark plate, lettered in
// the metal's own colour, and the tag is cut into the metal beside it. One
// fixed width per size, so a column of them lines up whatever each says.
//
// The metals are marks, not palette colours: they hold in both themes. Only
// the plain badge follows the theme.
Item {
    id: root

    enum Size {
        Small,
        Medium,
        Large
    }

    /// The resolution, such as `4K` or `1080p`.
    required property string plate
    /// The dynamic range or tier beside the plate; empty below HD, where
    /// the plate takes the whole badge.
    property string tag: ""
    /// "gold", "silver", "bronze" or "plain".
    property string finish: "plain"
    property int size: QualityMedal.Size.Medium

    readonly property bool plain: finish !== "gold" && finish !== "silver" && finish !== "bronze"
    readonly property bool small: size === QualityMedal.Size.Small
    readonly property bool large: size === QualityMedal.Size.Large
    readonly property real inset: small ? 2 : 3
    readonly property real plateSize: small ? 10.5 : (large ? 15 : 13)
    readonly property real tagSize: small ? 8.5 : (large ? 12 : 10.5)

    // Top, the two stops either side of the middle, bottom.
    readonly property list<color> metal: {
        if (finish === "gold")
            return ["#f8e7a6", "#e7c25c", "#c79a2e", "#ebcc72"]
        if (finish === "silver")
            return ["#f4f6f9", "#c9cfd8", "#959daa", "#dde2e8"]
        return ["#f3cfac", "#cf9468", "#a2663d", "#ddaa80"]
    }
    readonly property list<color> lettering: {
        if (finish === "gold")
            return ["#f8e7a6", "#d3a63a"]
        if (finish === "silver")
            return ["#ffffff", "#aeb6c2"]
        return ["#f6d2ae", "#c08356"]
    }
    readonly property color tagInk: {
        if (plain)
            return HaloTheme.palette.badgeDetailText
        if (finish === "gold")
            return "#14100a"
        return finish === "silver" ? "#15181d" : "#1c120b"
    }

    implicitWidth: small ? 78 : (large ? 112 : 96)
    implicitHeight: small ? 22 : (large ? 36 : 30)

    Accessible.role: Accessible.StaticText
    Accessible.name: tag.length > 0 ? plate + " " + tag : plate

    component BadgeText: AppText {
        required property real letteringSize

        textFormat: Text.PlainText
        renderType: Text.QtRendering
        font.family: HaloTheme.monoFamily
        font.weight: Font.Bold
        // font.pixelSize takes whole numbers. Keep the half-pixel sizes of the WinUI badge.
        font.pointSize: letteringSize * 72 / 96
    }

    Rectangle {
        anchors.fill: parent
        radius: root.small ? 5 : 6
        visible: root.plain
        color: HaloTheme.palette.badgeFill
        border.width: PixelAlign.grid.pixels(1)
        PixelAlign.enabled: true
        border.color: HaloTheme.palette.badgeStroke
    }

    Rectangle {
        anchors.fill: parent
        radius: root.small ? 5 : 6
        visible: !root.plain
        border.width: PixelAlign.grid.pixels(1)
        PixelAlign.enabled: true
        border.color: "#59000000"
        gradient: Gradient {
            GradientStop {
                position: 0
                color: root.metal[0]
            }
            GradientStop {
                position: 0.46
                color: root.metal[1]
            }
            GradientStop {
                position: 0.54
                color: root.metal[2]
            }
            GradientStop {
                position: 1
                color: root.metal[3]
            }
        }
    }

    Rectangle {
        id: plateBox

        x: root.inset + 1
        y: root.inset + 1
        height: parent.height - 2 * (root.inset + 1)
        width: root.tag.length > 0
               ? Math.max(root.small ? 40 : (root.large ? 56 : 48),
                          plateText.implicitWidth + (root.small ? 10 : 12))
               : parent.width - 2 * (root.inset + 1)
        radius: root.small ? 3 : 4
        color: root.plain ? HaloTheme.palette.badgePlate : "#0b0b0d"

        BadgeText {
            id: plateText

            anchors.centerIn: parent
            text: root.plate
            color: root.plain ? HaloTheme.palette.badgeTierText : "#ffffff"
            letteringSize: root.plateSize
            font.letterSpacing: root.plateSize * 0.04
            // The metals letter the plate in a gradient: the text is the
            // mask of the gradient drawn below.
            visible: root.plain
            layer.enabled: !root.plain
        }

        Rectangle {
            id: ink

            anchors.fill: plateText
            visible: false
            layer.enabled: !root.plain
            gradient: Gradient {
                GradientStop {
                    position: 0
                    color: root.lettering[0]
                }
                GradientStop {
                    position: 1
                    color: root.lettering[1]
                }
            }
        }

        MultiEffect {
            anchors.fill: plateText
            visible: !root.plain
            source: ink
            maskEnabled: true
            maskSource: plateText
            // The glyphs' own antialiased alpha is the lettering's opacity;
            // the default hard threshold smeared small letters.
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1
        }
    }

    BadgeText {
        anchors.left: plateBox.right
        anchors.right: parent.right
        anchors.rightMargin: root.inset + 1
        anchors.verticalCenter: parent.verticalCenter
        visible: root.tag.length > 0
        horizontalAlignment: Text.AlignHCenter
        text: root.tag
        color: root.tagInk
        letteringSize: root.tagSize
        font.letterSpacing: root.tagSize * 0.08
    }
}
