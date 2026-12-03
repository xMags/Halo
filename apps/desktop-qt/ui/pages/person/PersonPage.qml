pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// A person: their photo, name, department and biography, then their films
// and series newest first, narrowed by the role they held.
Item {
    id: root

    required property PersonModel model
    required property Navigator navigator
    required property Breakpoints breakpoints

    readonly property real gutter: breakpoints.gutter

    function begin() {
        if (navigator.screen.name === "person")
            model.open(navigator.screen.tmdbId)
    }

    // The page may come into being after the screen was pushed (a launch that
    // opens a person), so it also looks when it is created.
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
        title: root.model.name.length > 0 ? root.model.name : qsTr("Person")
        gutter: root.gutter
        showBack: true
        onBackRequested: root.navigator.pop()
    }

    Label {
        anchors.centerIn: parent
        visible: root.model.error.length > 0
        text: root.model.error
        color: HaloTheme.palette.textSecondary
    }

    Flickable {
        anchors.top: head.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        clip: true
        contentWidth: width
        contentHeight: body.height + 32
        visible: root.model.error.length === 0

        Column {
            id: body

            x: root.gutter
            width: parent.width - 2 * root.gutter
            spacing: 22

            Row {
                width: parent.width
                spacing: 20

                Rectangle {
                    width: 120
                    height: 120
                    radius: 60
                    color: HaloTheme.palette.cardFill
                    clip: true

                    ArtImage {
                        anchors.fill: parent
                        radius: 60
                        source: root.model.photo
                        label: ""
                    }
                }

                Column {
                    width: parent.width - 140
                    spacing: 8

                    MonoLabel {
                        visible: root.model.department.length > 0
                        text: root.model.department.toUpperCase()
                        color: HaloTheme.palette.accent
                    }

                    Label {
                        width: parent.width
                        visible: root.model.biography.length > 0
                        wrapMode: Text.WordWrap
                        maximumLineCount: 6
                        elide: Text.ElideRight
                        text: root.model.biography
                        font.pixelSize: 14
                        color: HaloTheme.palette.textSecondary
                    }
                }
            }

            Segmented {
                visible: root.model.filters.length > 1
                labels: root.model.filters.map(f => f.label)
                currentIndex: Math.max(0, root.model.filters.findIndex(f => f.key === root.model.filter))
                onActivated: index => root.model.setFilter(root.model.filters[index].key)
            }

            Label {
                visible: root.model.partial
                text: qsTr("Some of their work could not be matched yet.")
                font.pixelSize: 12
                color: HaloTheme.palette.textTertiary
            }

            Grid {
                id: grid

                readonly property int fitColumns: Math.max(1, Math.floor((width + 14) / (root.breakpoints.posterWidth + 14)))
                readonly property real cellWidth: (width - (fitColumns - 1) * 14) / fitColumns

                width: parent.width
                columns: fitColumns
                columnSpacing: 14
                rowSpacing: 20

                Repeater {
                    model: root.model.credits

                    PosterCard {
                        required property var modelData

                        width: grid.cellWidth
                        title: modelData.name
                        metaLine: modelData.line
                        poster: modelData.poster
                        onClicked: root.navigator.push({ name: "detail", type: modelData.type, id: modelData.id })
                    }
                }
            }
        }
    }
}
