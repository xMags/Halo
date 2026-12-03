pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// Search: the box, a kind chip, and one query's results laid out once the
// catalogs have answered; later answers only fill in cards or add them after
// the last, so nothing under the pointer moves. Idle, it lists recent
// searches. A pasted link or id replaces the results with a card that says
// what it is and what Enter does.
Item {
    id: root

    required property SearchModel model
    required property Navigator navigator
    required property Breakpoints breakpoints

    readonly property real gutter: breakpoints.gutter
    readonly property bool hasPasted: Object.keys(model.pasted).length > 0
    readonly property bool hasTop: Object.keys(model.topMatch).length > 0

    function focusBox() {
        box.inputItem.forceActiveFocus()
        box.inputItem.selectAll()
    }

    function open(title) {
        navigator.push({ name: "detail", type: title.type, id: title.id })
    }

    onVisibleChanged: if (visible) focusBox()

    /// The Home search box was at (x, y) in the window and `width` wide: the
    /// field starts there and glides into its place.
    function glideFrom(x, y, width) {
        const target = box.mapToItem(null, 0, 0)
        glideScale.xScale = Math.max(0.2, width / box.width)
        glideScale.yScale = glideScale.xScale
        glideMove.x = x - target.x
        glideMove.y = y - target.y
        glideAnimation.restart()
    }

    ParallelAnimation {
        id: glideAnimation

        NumberAnimation { target: glideMove; property: "x"; to: 0; duration: 260; easing.type: Easing.OutCubic }
        NumberAnimation { target: glideMove; property: "y"; to: 0; duration: 260; easing.type: Easing.OutCubic }
        NumberAnimation { target: glideScale; property: "xScale"; to: 1; duration: 260; easing.type: Easing.OutCubic }
        NumberAnimation { target: glideScale; property: "yScale"; to: 1; duration: 260; easing.type: Easing.OutCubic }
    }

    SectionHeader {
        id: head

        width: parent.width
        title: qsTr("Search")
        gutter: root.gutter
    }

    SearchBox {
        id: box

        anchors.top: head.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.gutter
        anchors.rightMargin: root.gutter
        large: true
        transform: [
            Scale { id: glideScale; origin.x: 0; origin.y: 0 },
            Translate { id: glideMove }
        ]
        text: root.model.text
        onTextChanged: if (text !== root.model.text) root.model.text = text
        onAccepted: {
            if (root.hasPasted)
                root.model.openPasted()
            else
                root.model.submit(text)
        }
    }

    // Past searches and found names that hold what is typed, under the field.
    Rectangle {
        id: suggestionList

        property bool dismissed: false

        anchors.top: box.bottom
        anchors.topMargin: 2
        anchors.left: box.left
        anchors.right: box.right
        z: 10
        height: suggestionColumn.height + 8
        radius: 8
        color: HaloTheme.palette.sheetSurface
        border.width: 1
        border.color: HaloTheme.palette.cardStroke
        visible: box.inputItem.activeFocus && !dismissed && !root.hasPasted
                 && box.text.trim().length > 0 && root.model.suggestions.length > 0

        Connections {
            target: box

            function onTextChanged() { suggestionList.dismissed = false }
        }

        Column {
            id: suggestionColumn

            y: 4
            width: parent.width

            Repeater {
                model: root.model.suggestions

                Item {
                    id: suggestion

                    required property string modelData

                    width: suggestionColumn.width
                    height: 36

                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 2
                        radius: 6
                        color: HaloTheme.palette.controlFill
                        visible: hover.hovered
                    }

                    Label {
                        anchors.verticalCenter: parent.verticalCenter
                        x: 14
                        width: parent.width - 28
                        elide: Text.ElideRight
                        text: suggestion.modelData
                    }

                    HoverHandler { id: hover }

                    TapHandler {
                        onTapped: {
                            suggestionList.dismissed = true
                            box.text = suggestion.modelData
                            root.model.submit(suggestion.modelData)
                        }
                    }
                }
            }
        }
    }

    Segmented {
        id: kind

        anchors.top: box.bottom
        anchors.topMargin: 12
        anchors.left: parent.left
        anchors.leftMargin: root.gutter
        visible: !root.model.idle && !root.hasPasted
        labels: [qsTr("All"), qsTr("Movies"), qsTr("Series")]
        currentIndex: root.model.filter
        onActivated: index => root.model.filter = index
    }

    Row {
        anchors.verticalCenter: kind.verticalCenter
        anchors.left: kind.right
        anchors.leftMargin: 16
        spacing: 8
        visible: kind.visible && root.model.statusText.length > 0

        Spinner {
            anchors.verticalCenter: parent.verticalCenter
            visible: root.model.statusSpinner
        }

        Label {
            anchors.verticalCenter: parent.verticalCenter
            text: root.model.statusText
            font.pixelSize: 13
            color: root.model.statusFailed ? HaloTheme.palette.critical : HaloTheme.palette.textTertiary
        }
    }

    // A pasted link or id: what it is, and what Enter does.
    Rectangle {
        id: pastedCard

        anchors.top: box.bottom
        anchors.topMargin: 16
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.gutter
        anchors.rightMargin: root.gutter
        visible: root.hasPasted
        height: 84
        radius: 10
        color: HaloTheme.palette.cardFill
        border.width: 1
        border.color: root.model.pasted.tone === "bad" ? HaloTheme.palette.criticalStroke : HaloTheme.palette.cardStroke

        Column {
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.left
            anchors.leftMargin: 18
            anchors.right: openPasted.left
            anchors.rightMargin: 12
            spacing: 4

            Label {
                width: parent.width
                elide: Text.ElideRight
                text: root.model.pasted.title || ""
                font.pixelSize: 16
                font.weight: Font.DemiBold
            }

            Label {
                width: parent.width
                elide: Text.ElideRight
                text: root.model.pasted.message || ""
                font.pixelSize: 13
                color: HaloTheme.palette.textSecondary
            }
        }

        Button {
            id: openPasted

            anchors.right: parent.right
            anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            visible: root.model.pasted.kind === "imdbTitle" || root.model.pasted.kind === "webLink"
                     || (root.model.pasted.kind === "magnet" && (root.model.pasted.action || "none") !== "none")
            kind: root.model.pasted.action === "cancel" ? Button.Kind.DangerFill : Button.Kind.Accent
            text: root.model.pasted.kind === "webLink" ? qsTr("Play")
                  : (root.model.pasted.kind === "magnet" ? root.model.pasted.actionLabel : qsTr("Open title"))
            onClicked: root.model.openPasted()
        }
    }

    // Idle: recent searches.
    Item {
        anchors.top: box.bottom
        anchors.topMargin: 20
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.gutter
        anchors.rightMargin: root.gutter
        visible: root.model.idle && !root.hasPasted

        Label {
            visible: root.model.recent.length === 0
            text: qsTr("Search your add-ons and library. Paste an IMDb link or a video link to open it directly.")
            color: HaloTheme.palette.textSecondary
            wrapMode: Text.WordWrap
            width: parent.width
        }

        Column {
            visible: root.model.recent.length > 0
            width: parent.width
            spacing: 6

            Item {
                width: parent.width
                height: 32

                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Recent searches")
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }

                // Clearing the list is destructive: red.
                Button {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    kind: Button.Kind.SubtleDanger
                    text: qsTr("Clear")
                    onClicked: root.model.clearRecent()
                }
            }

            Repeater {
                model: root.model.recent

                delegate: Item {
                    id: recentRow

                    required property var modelData

                    width: parent.width
                    height: 40

                    Rectangle {
                        anchors.fill: parent
                        radius: 6
                        color: recentHover.hovered ? HaloTheme.palette.subtleHover : "transparent"
                    }

                    HoverHandler {
                        id: recentHover
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: root.model.submit(recentRow.modelData.term)
                    }

                    Icon {
                        x: 10
                        anchors.verticalCenter: parent.verticalCenter
                        name: "clock"
                        size: 16
                        color: HaloTheme.palette.textTertiary
                    }

                    Label {
                        anchors.left: parent.left
                        anchors.leftMargin: 38
                        anchors.right: removeRecent.left
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: recentRow.modelData.term
                    }

                    IconButton {
                        id: removeRecent

                        anchors.right: parent.right
                        anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        controlSize: 28
                        iconName: "close"
                        visible: recentHover.hovered
                        Accessible.name: qsTr("Remove from recent searches")
                        onClicked: root.model.removeRecent(recentRow.modelData.term)
                    }
                }
            }
        }
    }

    // Results.
    Flickable {
        id: scroll

        anchors.top: kind.bottom
        anchors.topMargin: 12
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        visible: !root.model.idle && !root.hasPasted
        clip: true
        contentWidth: width
        contentHeight: body.height + 24
        opacity: root.model.stale ? 0.5 : 1

        Behavior on opacity {
            NumberAnimation {
                duration: 120
            }
        }

        Column {
            id: body

            x: root.gutter
            width: scroll.width - 2 * root.gutter
            spacing: 20

            // Nothing to show yet: placeholders.
            Flow {
                width: parent.width
                spacing: 14
                visible: root.model.skeleton

                Repeater {
                    model: 12

                    PosterCardSkeleton {
                        width: root.breakpoints.posterWidth
                    }
                }
            }

            Label {
                visible: root.model.noAddons
                width: parent.width
                text: qsTr("No add-on can search. Add one in Settings.")
                color: HaloTheme.palette.textSecondary
            }

            InfoBar {
                width: parent.width
                visible: root.model.addonsUnreachable
                title: qsTr("Search could not reach your add-ons.")
                message: qsTr("Check your connection and try again.")

                Button {
                    text: qsTr("Try again")
                    onClicked: root.model.retry()
                }
            }

            Label {
                visible: root.model.nothingFound
                width: parent.width
                text: qsTr("Nothing found for “%1”.").arg(root.model.text.trim())
                color: HaloTheme.palette.textSecondary
            }

            Label {
                visible: root.model.filteredEmpty
                width: parent.width
                text: root.model.filter === 1 ? qsTr("No movies found.") : qsTr("No series found.")
                color: HaloTheme.palette.textSecondary
            }

            // People the words name.
            Row {
                visible: root.model.people.length > 0
                spacing: 18

                Repeater {
                    model: root.model.people

                    delegate: Item {
                        id: personCard

                        required property var modelData

                        width: 240
                        height: 76

                        Rectangle {
                            anchors.fill: parent
                            radius: 10
                            color: personHover.hovered ? HaloTheme.palette.subtleHover : HaloTheme.palette.cardFill
                            border.width: 1
                            border.color: HaloTheme.palette.cardStroke
                        }

                        HoverHandler {
                            id: personHover
                        }

                        TapHandler {
                            onTapped: root.navigator.push({ name: "person", tmdbId: personCard.modelData.tmdbId })
                        }

                        Rectangle {
                            x: 10
                            anchors.verticalCenter: parent.verticalCenter
                            width: 52
                            height: 52
                            radius: 26
                            clip: true
                            color: HaloTheme.palette.controlFill

                            ArtImage {
                                anchors.fill: parent
                                radius: 26
                                source: personCard.modelData.photo
                                label: ""
                            }
                        }

                        Column {
                            anchors.left: parent.left
                            anchors.leftMargin: 72
                            anchors.right: parent.right
                            anchors.rightMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 3

                            Label {
                                width: parent.width
                                elide: Text.ElideRight
                                text: personCard.modelData.name
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }

                            Label {
                                width: parent.width
                                elide: Text.ElideRight
                                text: personCard.modelData.line
                                font.pixelSize: 12
                                color: HaloTheme.palette.textSecondary
                            }
                        }
                    }
                }
            }

            // The best match, once, with its own card.
            Rectangle {
                visible: root.hasTop && (root.model.filter === 0 || root.model.topMatch.type === (root.model.filter === 1 ? "movie" : "series"))
                width: parent.width
                height: visible ? 150 : 0
                radius: 10
                color: HaloTheme.palette.cardFill
                border.width: 1
                border.color: HaloTheme.palette.cardStroke

                MouseArea {
                    anchors.fill: parent
                    onClicked: root.open(root.model.topMatch)
                }

                ArtImage {
                    x: 12
                    y: 12
                    width: 84
                    height: 126
                    radius: 6
                    source: root.model.topMatch.poster || ""
                    label: root.model.topMatch.name || ""
                }

                Column {
                    anchors.left: parent.left
                    anchors.leftMargin: 112
                    anchors.right: parent.right
                    anchors.rightMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6

                    MonoLabel {
                        text: qsTr("TOP MATCH")
                        color: HaloTheme.palette.accent
                    }

                    Label {
                        width: parent.width
                        elide: Text.ElideRight
                        text: root.model.topMatch.name || ""
                        font.pixelSize: 20
                        font.weight: Font.DemiBold
                    }

                    Label {
                        width: parent.width
                        elide: Text.ElideRight
                        text: [root.model.topMatch.type === "series" ? qsTr("Series") : qsTr("Movie"), root.model.topMatch.releaseInfo || ""].filter(t => t.length > 0).join("  ·  ")
                        font.pixelSize: 13
                        color: HaloTheme.palette.textSecondary
                    }

                    Label {
                        width: parent.width
                        maximumLineCount: 2
                        wrapMode: Text.WordWrap
                        elide: Text.ElideRight
                        text: root.model.topMatch.description || ""
                        font.pixelSize: 13
                        color: HaloTheme.palette.textTertiary
                    }
                }
            }

            // Titles already saved that match.
            Column {
                visible: root.model.library.length > 0
                width: parent.width
                spacing: 8

                Label {
                    text: qsTr("In your library")
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }

                Flow {
                    width: parent.width
                    spacing: 14

                    Repeater {
                        model: root.model.library

                        PosterCard {
                            required property var modelData

                            width: root.breakpoints.posterWidth
                            title: modelData.name || ""
                            metaLine: qsTr("IN LIBRARY")
                            poster: modelData.poster || ""
                            onClicked: root.open(modelData)
                            onContextMenuRequested: (x, y, keyboard) => {
                                const at = mapToItem(null, x, y)
                                root.navigator.showTitleMenu(modelData, at.x, at.y, keyboard)
                            }
                        }
                    }
                }
            }

            // The results: a grid that fills the row's width.
            Grid {
                id: grid

                readonly property int fitColumns: Math.max(1, Math.floor((width + 14) / (root.breakpoints.posterWidth + 14)))
                readonly property real cellWidth: (width - (fitColumns - 1) * 14) / fitColumns

                visible: root.model.results.length > 0
                width: parent.width
                columns: grid.fitColumns
                columnSpacing: 14
                rowSpacing: 20

                Repeater {
                    model: root.model.results

                    PosterCard {
                        required property var modelData

                        width: grid.cellWidth
                        title: modelData.name || ""
                        metaLine: modelData.releaseInfo || ""
                        poster: modelData.poster || ""
                        onClicked: root.open(modelData)
                        onContextMenuRequested: (x, y, keyboard) => {
                            const at = mapToItem(null, x, y)
                            root.navigator.showTitleMenu(modelData, at.x, at.y, keyboard)
                        }
                    }
                }
            }
        }
    }
}
