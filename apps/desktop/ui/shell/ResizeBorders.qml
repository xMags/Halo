pragma ComponentBehavior: Bound

import QtQuick
import Halo.App

// Resize borders for a window whose frame the app draws: a thin strip along
// each edge and a larger square at each corner, inside the window (it has no
// border of its own outside it). A press hands the resize to the system.
Item {
    id: root

    required property AppWindow windowFrame
    /// How far in from each edge a press resizes.
    property real edge: 5
    /// The corners' squares, larger so they are easy to find.
    property real corner: 14

    component Grip: MouseArea {
        id: grip

        required property int edges

        acceptedButtons: Qt.LeftButton
        onPressed: root.windowFrame.startResize(grip.edges)
    }

    Grip {
        x: root.corner
        width: root.width - 2 * root.corner
        height: root.edge
        edges: Qt.TopEdge
        cursorShape: Qt.SizeVerCursor
    }

    Grip {
        x: root.corner
        y: root.height - height
        width: root.width - 2 * root.corner
        height: root.edge
        edges: Qt.BottomEdge
        cursorShape: Qt.SizeVerCursor
    }

    Grip {
        y: root.corner
        width: root.edge
        height: root.height - 2 * root.corner
        edges: Qt.LeftEdge
        cursorShape: Qt.SizeHorCursor
    }

    Grip {
        x: root.width - width
        y: root.corner
        width: root.edge
        height: root.height - 2 * root.corner
        edges: Qt.RightEdge
        cursorShape: Qt.SizeHorCursor
    }

    // Each corner's square, an L along its two edges: the middle of the
    // square is page, not border.
    Repeater {
        model: [
            { edges: Qt.TopEdge | Qt.LeftEdge, right: false, bottom: false, cursor: Qt.SizeFDiagCursor },
            { edges: Qt.TopEdge | Qt.RightEdge, right: true, bottom: false, cursor: Qt.SizeBDiagCursor },
            { edges: Qt.BottomEdge | Qt.LeftEdge, right: false, bottom: true, cursor: Qt.SizeBDiagCursor },
            { edges: Qt.BottomEdge | Qt.RightEdge, right: true, bottom: true, cursor: Qt.SizeFDiagCursor }
        ]

        delegate: Item {
            id: cornerGrip

            required property var modelData

            x: modelData.right ? root.width - root.corner : 0
            y: modelData.bottom ? root.height - root.corner : 0
            width: root.corner
            height: root.corner

            Grip {
                y: cornerGrip.modelData.bottom ? parent.height - height : 0
                width: parent.width
                height: root.edge
                edges: cornerGrip.modelData.edges
                cursorShape: cornerGrip.modelData.cursor
            }

            Grip {
                x: cornerGrip.modelData.right ? parent.width - width : 0
                width: root.edge
                height: parent.height
                edges: cornerGrip.modelData.edges
                cursorShape: cornerGrip.modelData.cursor
            }
        }
    }
}
