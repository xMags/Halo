pragma ComponentBehavior: Bound

import QtQuick
import Halo.Ui

// The title page while it loads: where the hero's logo, facts, overview and
// buttons will be, in the page's own placeholder tone.
Item {
    id: root

    required property real gutter
    required property real heroHeight
    required property color tone

    component Block: Skeleton {
        color: root.tone
    }

    Column {
        x: root.gutter
        y: root.heroHeight - 40 - height
        width: Math.min(560, root.width - root.gutter * 2)

        Block { width: 340; height: 72; radius: 8 }
        Item { width: 1; height: 20 }
        Block { width: 300; height: 14 }
        Item { width: 1; height: 18 }
        Block { width: parent.width; height: 14 }
        Item { width: 1; height: 8 }
        Block { width: parent.width * 0.8; height: 14 }
        Item { width: 1; height: 28 }

        Row {
            spacing: 12

            Block { width: 140; height: 46; radius: 10 }
            Block { width: 46; height: 46; radius: 23 }
            Block { width: 46; height: 46; radius: 23 }
        }
    }
}
