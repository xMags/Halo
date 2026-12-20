import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The app's push button. `kind` picks the look; destructive actions always
// use one of the danger kinds.
T.Button {
    id: control

    enum Kind {
        Standard,
        Accent,
        OutlineAccent,
        Danger,
        DangerFill,
        Subtle,
        SubtleDanger
    }

    property int kind: Button.Kind.Standard
    /// A glyph from the Fluent set, drawn before the label; empty for none.
    property string iconName: ""
    /// The icon's colour, when it differs from the label's (a gold star).
    property color iconColor: ink
    property real iconSize: 16
    /// 28, 30, 32, 34 or 36.
    property int controlHeight: 32
    property real fontSize: controlHeight === 28 ? 13 : 14
    /// Semibold on the filled kinds, as the app's accent buttons are; a
    /// button copying the system's plain accent button sets Font.Normal.
    property int fontWeight: strong ? Font.DemiBold : Font.Normal

    readonly property bool subtle: kind === Button.Kind.Subtle || kind === Button.Kind.SubtleDanger
    readonly property bool strong: kind === Button.Kind.Accent || kind === Button.Kind.DangerFill
    readonly property color ink: {
        switch (kind) {
        case Button.Kind.Accent:
            return enabled ? HaloTheme.palette.onAccent : HaloTheme.palette.textQuaternary
        case Button.Kind.OutlineAccent:
            return HaloTheme.palette.accent
        case Button.Kind.Danger:
        case Button.Kind.SubtleDanger:
            return HaloTheme.palette.critical
        case Button.Kind.DangerFill:
            return "#ffffff"
        default:
            return HaloTheme.palette.textPrimary
        }
    }
    readonly property color plate: {
        const palette = HaloTheme.palette
        switch (kind) {
        case Button.Kind.Accent:
            if (!enabled)
                return palette.controlFillDisabled
            // Hover brightens the accent by 8 %.
            return hovered ? Qt.rgba(Math.min(1, palette.accentFill.r * 1.08),
                                     Math.min(1, palette.accentFill.g * 1.08),
                                     Math.min(1, palette.accentFill.b * 1.08), 1)
                           : palette.accentFill
        case Button.Kind.OutlineAccent:
            return palette.accentTint
        case Button.Kind.Danger:
        case Button.Kind.SubtleDanger:
            return hovered && enabled ? palette.criticalTint : "transparent"
        case Button.Kind.DangerFill:
            return hovered && enabled ? palette.dangerHover : palette.dangerFill
        case Button.Kind.Subtle:
            return hovered && enabled ? palette.subtleHover : "transparent"
        default:
            return hovered && enabled ? palette.controlHover : palette.controlFill
        }
    }
    readonly property color outline: {
        switch (kind) {
        case Button.Kind.Standard:
            return HaloTheme.palette.controlStroke
        case Button.Kind.OutlineAccent:
            return HaloTheme.palette.accent
        case Button.Kind.Danger:
            return HaloTheme.palette.critical
        default:
            return "transparent"
        }
    }

    implicitHeight: controlHeight
    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    horizontalPadding: {
        if (subtle)
            return 10
        switch (controlHeight) {
        case 28:
            return 11
        case 30:
            return 13
        case 34:
            return 15
        case 36:
            return 18
        default:
            return 16
        }
    }
    verticalPadding: 0
    spacing: subtle || controlHeight === 30 ? 8 : (controlHeight === 28 ? 7 : 9)
    hoverEnabled: true
    // The accent button keeps full strength when disabled and changes its
    // colours instead.
    opacity: enabled || kind === Button.Kind.Accent ? 1 : 0.45

    // Centred, so a button stretched wider than its label keeps it in the
    // middle.
    contentItem: Item {
        implicitWidth: row.implicitWidth
        implicitHeight: row.implicitHeight

        Row {
            id: row

            anchors.centerIn: parent
            spacing: control.spacing

            Icon {
                anchors.verticalCenter: parent.verticalCenter
                visible: control.iconName.length > 0
                name: control.iconName.length > 0 ? control.iconName : "add"
                color: control.iconColor
                size: control.iconSize
            }

            Label {
                anchors.verticalCenter: parent.verticalCenter
                visible: control.text.length > 0
                text: control.text
                color: control.ink
                font.pixelSize: control.fontSize
                font.weight: control.fontWeight
                PixelAlign.enabled: true
                PixelAlign.baseline: true
            }
        }
    }

    background: Surface {
        fill: control.plate
        stroke: control.outline

        FocusRing {
            visible: control.visualFocus
        }
    }
}
