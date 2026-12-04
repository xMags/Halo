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

        width: parent.width
        title: qsTr("Library")
        gutter: root.gutter
    }

    Row {
        id: bar

        anchors.top: head.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.gutter
        anchors.rightMargin: root.gutter
        height: 44
        spacing: 12

        Segmented {
            anchors.verticalCenter: parent.verticalCenter
            labels: [qsTr("All"), qsTr("Movies"), qsTr("Series")]
            counts: [String(root.model.counts.all), String(root.model.counts.movie), String(root.model.counts.series)]
            currentIndex: root.model.filter
            onActivated: index => root.model.filter = index
        }
    }

    Row {
        anchors.verticalCenter: bar.verticalCenter
        anchors.right: parent.right
        anchors.rightMargin: root.gutter
        spacing: 10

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

        anchors.top: bar.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.gutter
        anchors.rightMargin: root.gutter
        minimumCellWidth: root.breakpoints.posterWidth
        columnGap: 14
        rowGap: 20
        itemHeight: Math.round(itemWidth * 1.5) + 47
        model: root.model.items

        delegate: PosterCard {
            required property var modelData

            width: grid.itemWidth
            title: modelData.name || ""
            // The kind as the badge; the year and rating under the name.
            badge: (modelData.type || "").toUpperCase()
            metaLine: [modelData.releaseInfo || "",
                       parseFloat(modelData.imdbRating || "") > 0 ? "★ " + modelData.imdbRating.trim() : ""]
                      .filter(part => part.length > 0).join(" · ")
            poster: modelData.poster || ""
            // Stremio's poster for an IMDb title, when the saved link is dead
            // or mangled.
            posterFallback: Artwork.metahubPoster(modelData.id || "")
            onClicked: root.navigator.push({ name: "detail", type: modelData.type, id: modelData.id })
            onContextMenuRequested: (x, y, keyboard) => {
                const at = mapToItem(null, x, y)
                root.navigator.showTitleMenu(modelData, at.x, at.y, keyboard)
            }
        }
    }
}
