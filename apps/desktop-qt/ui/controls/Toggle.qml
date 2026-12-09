import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// An on/off switch: a 44 x 20 track and a knob that grows a little on hover.
T.Switch {
    id: control

    readonly property color trackFill: {
        const palette = HaloTheme.palette
        if (checked) {
            if (!enabled)
                return palette.accentFillDisabled
            const strength = down ? 0.8 : (hovered ? 0.9 : 1)
            return Qt.rgba(palette.accentFill.r, palette.accentFill.g, palette.accentFill.b,
                           strength)
        }
        if (!enabled)
            return "transparent"
        return down ? palette.controlAltFillQuaternary
                    : (hovered ? palette.controlAltFillTertiary : palette.controlAltFillSecondary)
    }
    readonly property color knobFill: {
        const palette = HaloTheme.palette
        if (checked)
            return enabled ? palette.onAccent : palette.onAccentDisabled
        return enabled ? palette.textSecondary : palette.textQuaternary
    }
    readonly property real knobSize: hovered && enabled ? 12 : 10.4

    implicitWidth: 44
    implicitHeight: 20
    hoverEnabled: true

    indicator: Item {
        width: 44
        height: 20

        // One flat shape, on whole device pixels: a solid pill when on, an
        // outline round a faint fill when off. Drawn as a fill inside a
        // separate ring, the two meet a fraction of a pixel apart at 125%
        // and the on state shows a lighter rim, which reads as raised.
        Rectangle {
            anchors.fill: parent
            radius: 10
            PixelAlign.enabled: true
            color: control.trackFill
            border.width: control.checked ? 0 : PixelAlign.grid.pixels(1)
            border.color: control.enabled ? HaloTheme.palette.controlStrongStroke
                                          : HaloTheme.palette.controlStrongStrokeDisabled

            FocusRing {
                visible: control.visualFocus
                controlRadius: 10
            }
        }

        Rectangle {
            // Centred on the same point at either size: 4.8 in from the
            // track's edge at rest.
            x: (control.checked ? 44 - 4.8 - 5.2 : 4.8 + 5.2) - width / 2
            anchors.verticalCenter: parent.verticalCenter
            width: control.knobSize
            height: control.knobSize
            radius: width / 2
            color: control.knobFill

            Behavior on width {
                NumberAnimation {
                    duration: 80
                    easing.type: Easing.InOutQuad
                }
            }
        }
    }
}
