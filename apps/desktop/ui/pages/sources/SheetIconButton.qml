import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The sources sheet's glyph buttons (the sort and the detail chevrons): a
// 36 px square whose Text3 glyph brightens to Text1 over a subtle fill.
T.AbstractButton {
    id: root

    required property string iconName
    property real iconSize: 14
    /// Shown under the pointer; empty for none.
    property string tip: ""

    width: 36
    height: 36
    focusPolicy: Qt.TabFocus
    hoverEnabled: true
    Accessible.name: tip

    background: Rectangle {
        radius: 4
        color: root.hovered || root.down ? HaloTheme.palette.subtleHover : "transparent"

        FocusRing {
            visible: root.visualFocus
        }
    }

    contentItem: Item {
        opacity: root.down ? 0.7 : 1

        Icon {
            anchors.centerIn: parent
            name: root.iconName
            size: root.iconSize
            color: root.hovered || root.down ? HaloTheme.palette.textPrimary : HaloTheme.palette.textTertiary
        }
    }

    ToolTip {
        visible: root.hovered && root.tip.length > 0
        text: root.tip
    }
}
