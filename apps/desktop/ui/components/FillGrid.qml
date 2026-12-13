import QtQuick
import QtQuick.Templates as T
import Halo.App

// A grid whose columns share the whole row: as many as fit at
// `minimumCellWidth`, stretched to fill the width, so a wide window leaves
// no empty band at the right. Only the cells in view exist.
//
// A delegate sizes itself to this grid's `itemWidth` by `itemHeight`.
Item {
    id: root

    /// The narrowest a cell may be.
    required property real minimumCellWidth
    property real columnGap: 0
    property real rowGap: 0
    /// Height of a cell that is `itemWidth` wide.
    required property real itemHeight

    property alias model: view.model
    property alias delegate: view.delegate
    property alias header: view.header
    property alias footer: view.footer
    property alias interactive: view.interactive
    property alias contentY: view.contentY
    property alias count: view.count
    /// The scrolling view itself, for what the aliases above do not cover.
    readonly property alias view: view

    readonly property int columns: Math.max(
        1, Math.floor((width + columnGap) / (minimumCellWidth + columnGap)))
    // Whole device pixels, so every cell and its art sit on the screen's pixels.
    readonly property real itemWidth: {
        const ratio = PixelAlign.grid.ratio
        return Math.floor((width - (columns - 1) * columnGap) / columns * ratio) / ratio
    }

    /// Room drawn around the cells but not laid out: a raised card grows into
    /// it under the pointer and casts its shadow into it. Narrower than the
    /// gaps, so no card beyond the edge shows in it.
    property real room: 12
    /// Empty room above the first row, scrolled away with it.
    property real topSpace: 0
    /// How far right of the grid its scrollbar sits: the page's gutter, so
    /// the bar runs along the page's edge, not beside the cards.
    property real scrollBarRoom: 0
    /// How far the cells have scrolled from the top.
    readonly property real scrolled: view.contentY - view.originY + view.topMargin

    SmoothWheel {
        flickable: view
    }

    // The grid with `room` at either side and at its ends, clipped there, so
    // the outer cards' growth and shadows are not cut at the grid's edge.
    Item {
        x: -root.room
        width: root.width + 2 * root.room
        height: root.height
        clip: true

        GridView {
            id: view

            // Each cell carries its trailing gap, so the view is one gap wider
            // than the row: the last column's gap falls outside the room, where
            // the clip takes it. Half a cell more again: at a fractional scale
            // a cell is a fraction of a pixel wide, and a view exactly
            // `columns` cells wide can divide to a hair under that, so the
            // view laid out a column fewer and left its width empty at the
            // right. The extra half never fits a column and the clip takes it.
            x: root.room
            width: (root.columns + 0.5) * cellWidth
            height: parent.height
            topMargin: root.room + root.topSpace

            // Outside the clipped band, so it is not cut by it.
            T.ScrollBar.vertical: ScrollBar {
                parent: root
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                anchors.rightMargin: -root.scrollBarRoom
            }
            bottomMargin: root.room
            cellWidth: root.itemWidth + root.columnGap
            cellHeight: root.itemHeight + root.rowGap
            boundsBehavior: Flickable.StopAtBounds
        }
    }
}
