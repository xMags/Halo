pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// Everything played, newest first, one row per video, as a timeline: each
// section (Today, Yesterday, Earlier this week, then a month) has its heading
// on the left and its videos as the rows of one card on the right. A row's
// buttons replace its time under the pointer. Clear history waits in the
// header's menu; a removal forgets the video's progress on every device.
Item {
    id: root

    required property HistoryModel model
    required property Navigator navigator
    required property Breakpoints breakpoints
    required property var dialogs

    readonly property real gutter: breakpoints.gutter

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

    Connections {
        target: root.model

        function onRemovalFailed(message) {
            root.dialogs.show({ title: qsTr("Could not clear your history"), body: message, primary: qsTr("OK") }, () => {})
        }
    }

    Column {
        id: head

        width: parent.width

        SectionHeader {
            width: parent.width
            title: qsTr("History")
            gutter: root.gutter
        }

        Item {
            width: parent.width
            height: 48

            SelectorBar {
                anchors.left: parent.left
                anchors.leftMargin: root.gutter
                anchors.verticalCenter: parent.verticalCenter
                labels: [qsTr("All (%1)").arg(root.model.counts.all), qsTr("Movies (%1)").arg(root.model.counts.movie), qsTr("Series (%1)").arg(root.model.counts.series), qsTr("In progress (%1)").arg(root.model.counts.inProgress)]
                currentIndex: root.model.view
                onActivated: index => root.model.view = index
            }

            Row {
                anchors.right: parent.right
                anchors.rightMargin: root.gutter
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8

                SearchBox {
                    width: 260
                    placeholderText: qsTr("Search history")
                    text: root.model.query
                    onTextChanged: root.model.query = text
                }

                IconButton {
                    id: moreButton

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
                            onClicked: root.askClear()
                        }
                    }
                }
            }
        }
    }

    InfoBar {
        id: failure

        anchors.top: head.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.gutter
        anchors.rightMargin: root.gutter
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

    ListView {
        id: list

        anchors.top: head.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.topMargin: failure.visible ? failure.height + 8 : 0
        clip: true
        spacing: 22
        model: root.model.groups
        bottomMargin: 24

        delegate: Item {
            id: section

            required property var modelData

            width: ListView.view.width
            height: card.height

            Column {
                x: root.gutter
                width: 150
                spacing: 4

                Label {
                    width: parent.width
                    elide: Text.ElideRight
                    text: section.modelData.label
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                }

                MonoLabel {
                    text: section.modelData.count
                    color: HaloTheme.palette.textTertiary
                }
            }

            Rectangle {
                id: card

                x: root.gutter + 170
                width: parent.width - x - root.gutter
                height: rows.height
                radius: 10
                color: HaloTheme.palette.cardFill
                border.width: 1
                border.color: HaloTheme.palette.cardStroke
                clip: true

                Column {
                    id: rows

                    width: parent.width

                    Repeater {
                        model: section.modelData.entries

                        delegate: Item {
                            id: entryRow

                            required property var modelData
                            required property int index

                            readonly property bool hot: hover.hovered || rowOpen.activeFocus

                            width: rows.width
                            height: 76

                            Rectangle {
                                anchors.fill: parent
                                color: entryRow.hot ? HaloTheme.palette.subtleHover : "transparent"
                            }

                            Rectangle {
                                visible: entryRow.index > 0
                                width: parent.width
                                height: 1
                                color: HaloTheme.palette.divider
                            }

                            HoverHandler {
                                id: hover
                            }

                            MouseArea {
                                id: rowOpen

                                anchors.fill: parent
                                activeFocusOnTab: true
                                Accessible.role: Accessible.Button
                                Accessible.name: entryRow.modelData.name + (entryRow.modelData.finished ? qsTr(": open details") : qsTr(": resume"))
                                onClicked: {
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
                                width: 40
                                height: 56
                                radius: 5
                                source: entryRow.modelData.poster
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
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                }

                                Row {
                                    spacing: 10

                                    MonoLabel {
                                        text: entryRow.modelData.tag
                                        color: HaloTheme.palette.textTertiary
                                    }

                                    Rectangle {
                                        visible: entryRow.modelData.showsProgress
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 120
                                        height: 3
                                        radius: 1.5
                                        color: HaloTheme.palette.controlStrongStroke

                                        Rectangle {
                                            width: Math.max(1, Math.round(120 * entryRow.modelData.progress))
                                            height: parent.height
                                            radius: 1.5
                                            color: HaloTheme.palette.accent
                                        }
                                    }

                                    Label {
                                        text: entryRow.modelData.stateText
                                        font.pixelSize: 12
                                        color: HaloTheme.palette.textSecondary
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
                                    font.pixelSize: 12
                                    color: HaloTheme.palette.textTertiary
                                }

                                Row {
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    visible: entryRow.hot
                                    spacing: 8

                                    Button {
                                        kind: Button.Kind.Accent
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
