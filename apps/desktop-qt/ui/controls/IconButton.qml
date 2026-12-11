import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A square button holding one glyph. `bare` drops the plate; `danger` draws
// the glyph in the critical colour, as every destructive control does.
T.Button {
    id: control

    required property string iconName
    /// 28, 30, 32, 34 or 36.
    /// `fluent` for the shared glyphs, `player` for the player's own set.
    property string iconSet: "fluent"
    property int controlSize: 32
    property real iconSize: 16
    property bool bare: false
    property bool danger: false
    /// Draws the glyph in the secondary ink.
    property bool quiet: false

    readonly property color ink: {
        if (danger)
            return enabled ? HaloTheme.palette.critical : HaloTheme.palette.textQuaternary
        if (quiet)
            return HaloTheme.palette.textSecondary
        return bare ? HaloTheme.palette.textTertiary : HaloTheme.palette.textPrimary
    }

    implicitWidth: controlSize
    implicitHeight: controlSize
    hoverEnabled: true
    // Disabled, it fades as a standard button does; a red one greys its
    // glyph instead.
    opacity: enabled || danger ? 1 : 0.45

    contentItem: Item {
        Icon {
            anchors.centerIn: parent
            set: control.iconSet
            name: control.iconName
            size: control.iconSize
            color: control.ink
        }
    }

    background: Surface {
        fill: {
            const palette = HaloTheme.palette
            if (control.bare && !control.enabled)
                return palette.controlFillDisabled
            if (control.hovered && control.enabled) {
                if (control.danger)
                    return palette.criticalTint
                return control.bare ? palette.subtleHover : palette.controlHover
            }
            return control.bare ? "transparent" : palette.controlFill
        }
        stroke: control.bare ? "transparent" : HaloTheme.palette.controlStroke

        FocusRing {
            visible: control.visualFocus
        }
    }
}
