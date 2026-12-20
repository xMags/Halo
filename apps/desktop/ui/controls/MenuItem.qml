import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// One row of a menu. `checkable` reserves the mark column; the mark is a
// tick, or a bullet when `radio` is set. Destructive entries are `danger`.
T.AbstractButton {
    id: control

    /// A Fluent glyph before the label; empty for none.
    property string iconName: ""
    property bool danger: false
    property bool radio: false
    /// Gap between glyph and label: 10 in a menu, 12 in a right-click menu.
    property real gap: 10

    readonly property color ink: {
        if (!enabled)
            return HaloTheme.palette.textQuaternary
        return danger ? HaloTheme.palette.critical : HaloTheme.palette.textPrimary
    }

    implicitWidth: row.implicitWidth + 20
    implicitHeight: 34
    hoverEnabled: true

    contentItem: Item {
        Row {
            id: row

            x: 10
            anchors.verticalCenter: parent.verticalCenter
            spacing: control.gap

            Item {
                anchors.verticalCenter: parent.verticalCenter
                visible: control.checkable
                width: 14
                height: 16

                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: control.checked && !control.radio
                    name: "check"
                    size: 12
                    color: HaloTheme.palette.accent
                }

                // The radio mark: a small bullet in the middle of the slot.
                Rectangle {
                    anchors.centerIn: parent
                    visible: control.checked && control.radio
                    width: 6
                    height: 6
                    radius: 3
                    color: HaloTheme.palette.accent
                }
            }

            Icon {
                anchors.verticalCenter: parent.verticalCenter
                visible: control.iconName.length > 0
                name: control.iconName.length > 0 ? control.iconName : "add"
                color: control.ink
            }

            Label {
                anchors.verticalCenter: parent.verticalCenter
                text: control.text
                color: control.ink
                // Leaves room for the padding, mark and glyph in a menu held
                // to its widest allowed size.
                width: Math.min(implicitWidth, 260)
                elide: Text.ElideRight
                PixelAlign.enabled: true
                PixelAlign.baseline: true
            }
        }
    }

    background: Rectangle {
        radius: 4
        color: (control.hovered || control.visualFocus) && control.enabled
               ? HaloTheme.palette.subtleHover : "transparent"

        Rectangle {
            anchors.fill: parent
            radius: 4
            color: "transparent"
            border.width: PixelAlign.grid.pixels(2)
            PixelAlign.enabled: true
            border.color: HaloTheme.palette.accent
            visible: control.visualFocus
        }
    }
}
