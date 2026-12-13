pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// "See all": one shelf's titles as a grid that fills the row's width, with
// more pages asked for when the grid is scrolled to its end.
Item {
    id: root

    required property CatalogPager pager
    required property Navigator navigator
    required property Breakpoints breakpoints

    readonly property real gutter: breakpoints.gutter
    readonly property var screen: navigator.screen

    /// The visit the list was started for: Back to the same visit keeps the
    /// pages loaded and the scroll.
    property int startedEntry: -1

    function begin() {
        if (screen.name !== "catalog" || navigator.entry === startedEntry)
            return
        startedEntry = navigator.entry
        pager.start(screen)
    }

    Component.onCompleted: begin()

    Connections {
        target: root.navigator
        function onScreenChanged() {
            root.begin()
        }
    }

    SectionHeader {
        id: head

        width: parent.width
        title: root.screen.title || ""
        gutter: root.gutter
        showBack: true
        onBackRequested: root.navigator.pop()

        MonoLabel {
            text: root.screen.source || qsTr("%1 TITLES").arg(root.pager.items.length)
        }
    }

    FillGrid {
        id: grid

        anchors.top: head.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.gutter
        anchors.rightMargin: root.gutter
        scrollBarRoom: root.gutter
        minimumCellWidth: root.breakpoints.posterWidth
        columnGap: 14
        rowGap: 20
        itemHeight: Math.round(itemWidth * 1.5) + 47
        model: root.pager.items

        delegate: PosterCard {
            required property var modelData

            width: grid.itemWidth
            title: modelData.name || ""
            metaLine: modelData.releaseInfo || ""
            poster: modelData.poster || ""
            // Stremio's poster for an IMDb title, when the add-on's own link
            // is dead or mangled.
            posterFallback: Artwork.metahubPoster(modelData.id || "")
            placeholder: modelData.type === "series" ? "series" : "movie"
            look: PosterCard.Look.Raised
            onClicked: root.navigator.push({ name: "detail", type: modelData.type, id: modelData.id })
            onContextMenuRequested: (x, y, keyboard) => {
                const at = mapToItem(null, x, y)
                root.navigator.showTitleMenu(modelData, at.x, at.y, keyboard)
            }
        }

        // Near the end: ask for the next page.
        view.onContentYChanged: {
            if (view.contentHeight - view.contentY - view.height < 400)
                root.pager.loadMore()
        }
    }
}
