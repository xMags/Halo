import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A text-only command in the accent ink.
T.Button {
    id: control

    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    implicitHeight: implicitContentHeight + topPadding + bottomPadding
    horizontalPadding: 8
    verticalPadding: 3
    hoverEnabled: true

    contentItem: Label {
        text: control.text
        color: HaloTheme.palette.accent
        PixelAlign.enabled: true
        PixelAlign.baseline: true
    }

    background: Surface {
        fill: control.hovered && control.enabled ? HaloTheme.palette.subtleHover : "transparent"

        FocusRing {
            visible: control.visualFocus
        }
    }
}
