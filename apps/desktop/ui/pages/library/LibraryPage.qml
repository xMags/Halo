pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// The titles saved to the account: a grid that fills the row, filtered by
// kind and sorted. Titles are added and removed from their own page.
Item {
    id: root

    required property LibraryModel model
    required property Navigator navigator
    required property Breakpoints breakpoints

    readonly property real gutter: breakpoints.gutter

    SectionHeader {
        id: head

        // Above the grid, which scrolls up under its tab row.
        z: 1
        width: parent.width
        title: qsTr("Library")
        gutter: root.gutter
        scrolled: grid.scrolled
        backdrop: grid
        tabs: [qsTr("All (%1)").arg(root.model.counts.all), qsTr("Movies (%1)").arg(root.model.counts.movie),
               qsTr("Series (%1)").arg(root.model.counts.series)]
        currentTab: root.model.filter
        onTabActivated: index => root.model.filter = index

        Label {
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Sort by")
            color: HaloTheme.palette.textTertiary
        }

        ComboBox {
            anchors.verticalCenter: parent.verticalCenter
            labels: [qsTr("Recently added"), qsTr("Title A–Z"), qsTr("Recently watched")]
            currentIndex: root.model.sort
            onActivated: index => root.model.sort = index
        }
    }

    Label {
        anchors.centerIn: parent
        visible: root.model.note.length > 0
        text: root.model.note
        color: HaloTheme.palette.textSecondary
    }

    FillGrid {
        id: grid

        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.gutter
        anchors.rightMargin: root.gutter
        scrollBarRoom: root.gutter
        topSpace: head.implicitHeight
        minimumCellWidth: root.breakpoints.posterWidth
        columnGap: 14
        rowGap: 20
        itemHeight: Math.round(itemWidth * 1.5) + 47
        model: root.model.items

        delegate: PosterCard {
            required property var modelData

            width: grid.itemWidth
            title: modelData.name || ""
            // The year and rating under the name; the tabs say the kind.
            metaLine: [modelData.releaseInfo || "",
                       parseFloat(modelData.imdbRating || "") > 0 ? "★ " + modelData.imdbRating.trim() : ""]
                      .filter(part => part.length > 0).join(" · ")
            poster: modelData.poster || ""
            // Stremio's poster for an IMDb title, when the saved link is dead
            // or mangled.
            posterFallback: Artwork.metahubPoster(modelData.id || "")
            placeholder: modelData.type === "series" ? "series" : "movie"
            look: PosterCard.Look.Raised
            onClicked: root.navigator.push({ name: "detail", type: modelData.type, id: modelData.id })
            onContextMenuRequested: (x, y, keyboard) => {
                const at = mapToItem(null, x, y)
                root.navigator.showTitleMenu(modelData, at.x, at.y, keyboard)
            }
        }
    }
}
