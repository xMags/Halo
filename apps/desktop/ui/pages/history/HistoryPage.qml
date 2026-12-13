pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// Everything played, newest first, one row per video, as a timeline: each
// section (Today, Yesterday, Earlier this week, then a month) has its heading
// on the left and its videos as the rows of one card on the right. A row's
// buttons replace its time under the pointer, and its right-click menu also
// opens the title's page and keeps it in the library. Clear history waits in
// the header's menu; a removal forgets the video's progress on every device.
Item {
    id: root

    required property HistoryModel model
    required property Navigator navigator
    required property Breakpoints breakpoints
    required property var dialogs
    required property LibraryModel library
    required property ContextMenu contextMenu

    readonly property real gutter: breakpoints.gutter
    // The header and the list share one column, capped at 1100 and centred
    // past it, so a wide window does not strand a row's time far from its
    // title.
    readonly property real inset: Math.max(gutter, (width - 1100) / 2)
    readonly property real listWidth: width - 2 * inset

    function askClear() {
        const count = model.total()
        if (count === 0)
            return
        dialogs.show({
            title: qsTr("Clear your watch history?"),
            body: qsTr("This forgets all %1 videos you have played: where you stopped, what you watched, and everything in Continue watching. It cannot be undone.").arg(count),
            primary: qsTr("Clear history"),
            close: qsTr("Cancel"),
            destructive: true
        }, confirmed => {
            if (confirmed)
                model.clear()
        })
    }

    function play(entry) {
        navigator.openSheet({ type: entry.type, videoId: entry.videoId, itemId: entry.itemId, metaId: entry.metaId, title: entry.name })
    }

    // A row's menu, at (x, y) in the window.
    function showMenu(entry, x, y, keyboard) {
        // The library keeps titles, not videos: the row's show or film.
        const title = { type: entry.type, id: entry.metaId, name: entry.name, poster: entry.poster }
        const saved = library.contains(title)
        contextMenu.openAt(x, y, [
            {
                label: entry.finished ? qsTr("Play again") : qsTr("Resume"),
                icon: "play",
                action: () => root.play(entry)
            },
            {
                label: qsTr("Open details"),
                icon: "info",
                action: () => root.navigator.push({ name: "detail", type: entry.type, id: entry.metaId })
            },
            { separator: true },
            saved
                ? { label: qsTr("Remove from library"), icon: "unfavorite", danger: true, action: () => root.library.toggle(title) }
                : { label: qsTr("Add to library"), icon: "star", action: () => root.library.toggle(title) },
            { separator: true },
            {
                label: qsTr("Remove from history"),
                icon: "delete",
                danger: true,
                action: () => root.model.remove(entry.videoId)
            }
        ], keyboard)
    }

    Connections {
        target: root.model

        function onRemovalFailed(message) {
            root.dialogs.show({ title: qsTr("Could not clear your history"), body: message, primary: qsTr("OK") }, () => {})
        }
    }

    SectionHeader {
        id: head

        // Above the list, which scrolls up under its tab row.
        z: 1
        width: parent.width
        title: qsTr("History")
        gutter: root.inset
        scrolled: list.contentY - list.originY + list.topMargin
        backdrop: list
        tabs: [qsTr("All (%1)").arg(root.model.counts.all), qsTr("Movies (%1)").arg(root.model.counts.movie),
               qsTr("Series (%1)").arg(root.model.counts.series),
               qsTr("In progress (%1)").arg(root.model.counts.inProgress)]
        currentTab: root.model.view
        onTabActivated: index => root.model.view = index

        SearchBox {
            anchors.verticalCenter: parent.verticalCenter
            width: Math.max(160, Math.min(280, head.controlsWidth - 32 - 8))
            placeholderText: qsTr("Search history")
            text: root.model.query
            onTextChanged: root.model.query = text
        }

        IconButton {
            id: moreButton

            anchors.verticalCenter: parent.verticalCenter
            controlSize: 32
            iconName: "more"
            Accessible.name: qsTr("More history actions")
            onClicked: moreMenu.open()

            Menu {
                id: moreMenu

                y: moreButton.height + 4
                x: moreButton.width - width

                MenuItem {
                    iconName: "delete"
                    text: qsTr("Clear history…")
                    danger: true
                    enabled: root.model.canClear
                    onClicked: {
                        // Out of the way of the question it asks.
                        moreMenu.close()
                        root.askClear()
                    }
                }
            }
        }
    }

    InfoBar {
        id: failure

        // Under the tab row, and stays there while the list scrolls.
        z: 1
        anchors.top: head.bottom
        anchors.topMargin: -head.collapsed
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.inset
        anchors.rightMargin: root.inset
        visible: root.model.failed
        title: qsTr("Your history could not be loaded.")
        message: qsTr("Check the connection to your Halo server.")

        Button {
            text: qsTr("Retry")
            onClicked: root.model.refresh()
        }
    }

    Label {
        anchors.centerIn: parent
        visible: root.model.note.length > 0
        text: root.model.note
        color: HaloTheme.palette.textSecondary
    }

    SmoothWheel {
        flickable: list
    }

    ListView {
        id: list

        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        topMargin: head.implicitHeight + (failure.visible ? failure.height + 8 : 16)
        clip: true
        T.ScrollBar.vertical: ScrollBar {}
        spacing: 28
        model: root.model.groups
        bottomMargin: 40

        delegate: Item {
            id: section

            required property var modelData

            width: ListView.view.width
            height: card.height

            // The section's heading in a 160 px column beside its videos.
            Column {
                x: root.inset
                y: 13
                width: 160
                spacing: 2

                AppText {
                    // At this size Qt's native Segoe Semibold fills the edges more heavily
                    // than WinUI. A lighter variable weight needs a little extra spacing.
                    readonly property bool tuneWeight: isWindowsVariableSegoe(HaloTheme.sansFamily)

                    width: parent.width
                    elide: Text.ElideRight
                    text: section.modelData.label
                    color: HaloTheme.palette.textPrimary
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 15
                    font.weight: tuneWeight ? 525 : Font.DemiBold
                    font.letterSpacing: tuneWeight ? 0.12 : 0
                    // Scrolling can put the baseline between two device pixels.
                    PixelAlign.enabled: tuneWeight
                    PixelAlign.baseline: true
                    lineHeightMode: Text.FixedHeight
                    lineHeight: 20
                    textFormat: Text.PlainText
                }

                AppText {
                    text: section.modelData.count
                    color: HaloTheme.palette.textTertiary
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 13
                    lineHeightMode: Text.FixedHeight
                    lineHeight: 18
                    textFormat: Text.PlainText
                }
            }

            Rectangle {
                id: card

                x: root.inset + 160 + 24
                width: root.listWidth - 160 - 24
                height: rows.height + 2
                radius: 8
                color: HaloTheme.palette.cardFill
                border.width: PixelAlign.grid.pixels(1)
                PixelAlign.enabled: true
                border.color: HaloTheme.palette.cardStroke
                clip: true

                Column {
                    id: rows

                    x: 1
                    y: 1
                    width: parent.width - 2

                    Repeater {
                        model: section.modelData.entries

                        delegate: Item {
                            id: entryRow

                            required property var modelData
                            required property int index

                            readonly property bool hot: hover.hovered || rowOpen.activeFocus

                            width: rows.width
                            height: 70

                            Rectangle {
                                anchors.fill: parent
                                color: entryRow.hot ? HaloTheme.palette.subtleHover : "transparent"
                            }

                            // The rule between rows starts past the poster.
                            Rectangle {
                                visible: entryRow.index > 0
                                x: 62
                                width: parent.width - 62
                                height: PixelAlign.hairline
                                PixelAlign.enabled: true
                                color: HaloTheme.palette.cardStroke
                            }

                            HoverHandler {
                                id: hover
                            }

                            MouseArea {
                                id: rowOpen

                                anchors.fill: parent
                                activeFocusOnTab: true
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                Accessible.role: Accessible.Button
                                Accessible.name: entryRow.modelData.name + (entryRow.modelData.finished ? qsTr(": open details") : qsTr(": resume"))
                                Keys.onMenuPressed: {
                                    const at = entryRow.mapToItem(null, 62, entryRow.height)
                                    root.showMenu(entryRow.modelData, at.x, at.y, true)
                                }
                                onClicked: mouse => {
                                    if (mouse.button === Qt.RightButton) {
                                        const at = entryRow.mapToItem(null, mouse.x, mouse.y)
                                        root.showMenu(entryRow.modelData, at.x, at.y, false)
                                        return
                                    }
                                    if (entryRow.modelData.finished)
                                        root.navigator.push({ name: "detail", type: entryRow.modelData.type, id: entryRow.modelData.metaId })
                                    else
                                        root.play(entryRow.modelData)
                                }
                            }

                            ArtImage {
                                id: thumb

                                x: 12
                                anchors.verticalCenter: parent.verticalCenter
                                width: 36
                                height: 54
                                radius: 4
                                source: entryRow.modelData.poster
                                // Stremio's poster for an IMDb title, when the
                                // saved link is dead or mangled.
                                fallback: Artwork.metahubPoster(entryRow.modelData.metaId || "")
                                label: ""
                            }

                            Column {
                                anchors.left: thumb.right
                                anchors.leftMargin: 14
                                anchors.right: end.left
                                anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 6

                                Label {
                                    width: parent.width
                                    elide: Text.ElideRight
                                    text: entryRow.modelData.name
                                    font.pixelSize: 15
                                }

                                Row {
                                    height: 20
                                    spacing: 10

                                    // The kind or episode, as a small mono chip.
                                    Rectangle {
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: tagText.implicitWidth + 12
                                        height: 20
                                        radius: 4
                                        color: HaloTheme.palette.controlFill
                                        border.width: PixelAlign.grid.pixels(1)
                                        PixelAlign.enabled: true
                                        border.color: HaloTheme.palette.controlStroke

                                        AppText {
                                            id: tagText

                                            anchors.centerIn: parent
                                            text: entryRow.modelData.tag
                                            color: HaloTheme.palette.textSecondary
                                            font.family: HaloTheme.monoFamily
                                            font.pixelSize: 11
                                            font.weight: Font.Bold
                                            font.letterSpacing: 0.44
                                            textFormat: Text.PlainText
                                        }
                                    }

                                    Rectangle {
                                        visible: entryRow.modelData.showsProgress
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 120
                                        height: 4
                                        radius: 2
                                        color: root.HaloTheme.dark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0, 0, 0, 0.12)

                                        Rectangle {
                                            width: Math.max(1, Math.round(120 * entryRow.modelData.progress))
                                            height: parent.height
                                            radius: 2
                                            color: HaloTheme.palette.accent
                                        }
                                    }

                                    Row {
                                        anchors.verticalCenter: parent.verticalCenter
                                        spacing: 6

                                        Icon {
                                            anchors.verticalCenter: parent.verticalCenter
                                            visible: entryRow.modelData.finished === true
                                            name: "check"
                                            size: 12
                                            color: HaloTheme.palette.success
                                        }

                                        Label {
                                            anchors.verticalCenter: parent.verticalCenter
                                            text: entryRow.modelData.stateText
                                            font.pixelSize: 13
                                            color: HaloTheme.palette.textSecondary
                                        }
                                    }
                                }
                            }

                            Item {
                                id: end

                                anchors.right: parent.right
                                anchors.rightMargin: 14
                                anchors.verticalCenter: parent.verticalCenter
                                width: 190
                                height: 36

                                Label {
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    visible: !entryRow.hot
                                    text: entryRow.modelData.time
                                    font.pixelSize: 13
                                    color: HaloTheme.palette.textTertiary
                                }

                                Row {
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    visible: entryRow.hot
                                    spacing: 8

                                    // As Halo Desktop's history row: the system's
                                    // plain accent button, regular weight, with a
                                    // 12 px glyph.
                                    Button {
                                        kind: Button.Kind.Accent
                                        fontWeight: Font.Normal
                                        iconName: entryRow.modelData.finished ? "retry" : "play"
                                        iconSize: 12
                                        spacing: 8
                                        text: entryRow.modelData.finished ? qsTr("Play again") : qsTr("Resume")
                                        onClicked: root.play(entryRow.modelData)
                                    }

                                    // Removing a row is destructive: red, with a trash can.
                                    IconButton {
                                        controlSize: 32
                                        danger: true
                                        iconName: "delete"
                                        Accessible.name: qsTr("Remove from history")
                                        onClicked: root.model.remove(entryRow.modelData.videoId)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
