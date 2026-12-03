pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// The sources sheet: a panel beside the page listing every source the
// add-ons offer for one video, ranked for this device. The first card in the
// recommended order is the pick. Choosing a source hands its stream on
// (`sourceChosen`); the player takes it from there.
Item {
    id: root

    required property SourcesModel model
    required property Navigator navigator
    required property DownloadsModel downloads

    signal sourceChosen(var source, var subject)
    signal saveRequested(var source, var subject)
    signal copyRequested(string text)
    signal playSavedRequested(string jobId)

    readonly property bool shown: navigator.sheetOpen

    visible: opacity > 0
    opacity: shown ? 1 : 0
    enabled: shown

    Behavior on opacity {
        NumberAnimation {
            duration: 150
        }
    }

    onShownChanged: {
        if (shown)
            model.load(navigator.sheet)
        else
            model.clear()
    }

    Keys.onEscapePressed: navigator.closeSheet()

    // The scrim: a click outside closes the sheet.
    Rectangle {
        anchors.fill: parent
        color: "#66000000"

        TapHandler {
            onTapped: root.navigator.closeSheet()
        }
    }

    Rectangle {
        id: panel

        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        width: Math.min(480, parent.width)
        color: HaloTheme.palette.sheetSurface
        border.width: 1
        border.color: HaloTheme.palette.cardStroke

        // Swallows clicks so the scrim does not see them.
        TapHandler {}

        Column {
            id: head

            x: 24
            y: 20
            width: parent.width - 48
            spacing: 6

            Item {
                width: parent.width
                height: 28

                Kicker {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("SOURCES")
                }

                IconButton {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    controlSize: 28
                    iconName: "close"
                    Accessible.name: qsTr("Close")
                    onClicked: root.navigator.closeSheet()
                }
            }

            Label {
                width: parent.width
                elide: Text.ElideRight
                text: root.model.subject.title || ""
                font.family: HaloTheme.displayFamily
                font.pixelSize: 24
                font.weight: Font.Bold
            }

            MonoLabel {
                visible: text.length > 0
                text: [root.model.subject.episodeLabel || "", root.model.subject.showName !== root.model.subject.title ? (root.model.subject.showName || "") : ""]
                      .filter(t => t.length > 0).join("  ·  ")
            }

            MonoLabel {
                text: root.model.summary
            }

            Item {
                width: 1
                height: 4
            }

            Segmented {
                labels: [qsTr("All"), qsTr("4K"), qsTr("Full HD"), qsTr("HD")]
                counts: root.model.filterCounts.map(n => String(n))
                currentIndex: root.model.filter
                onActivated: index => root.model.filter = index
            }

            ComboBox {
                labels: root.model.sortNames
                currentIndex: root.model.sort
                onActivated: index => root.model.sort = index
            }
        }

        Spinner {
            anchors.centerIn: parent
            visible: root.model.loading
            size: 28
        }

        // Nothing to list: nobody answered, nobody had a file, or the filter hides them all.
        Column {
            readonly property bool poolEmpty: root.model.filterCounts.length > 0 && root.model.filterCounts[0] === 0

            anchors.centerIn: parent
            width: parent.width - 80
            spacing: 8
            // When nobody could be reached the banner above says so, with its own button.
            visible: !root.model.loading && root.model.entries.length === 0
                     && root.model.subject.title !== undefined
                     && !(banner.visible && banner.nothingAnswered)

            Label {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: 16
                font.weight: Font.DemiBold
                text: banner.nothingAnswered && root.model.failedAddons > 0 ? qsTr("Nothing could be reached")
                    : (parent.poolEmpty ? qsTr("Nothing playable came back") : qsTr("No source matches that filter"))
            }

            Label {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                color: HaloTheme.palette.textSecondary
                text: banner.nothingAnswered && root.model.failedAddons > 0
                    ? qsTr("Check your connection, or ask the add-ons again.")
                    : (parent.poolEmpty ? qsTr("Every add-on answered, and none had a file for this. This usually clears up within a day of release.")
                                        : qsTr("Try All, or widen the quality you are willing to accept."))
            }

            Button {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: root.model.failedAddons > 0 || parent.poolEmpty
                text: qsTr("Try again")
                onClicked: root.model.retry()
            }
        }

            // A copy already on this device: it plays without the network.
    Item {
                id: savedCopy

                // Read again whenever the list of downloads or what is running changes.
                readonly property var copy: {
                    const rows = root.downloads.count + root.downloads.active
                    return rows >= 0 ? root.downloads.copyOf(root.model.subject.videoId || "") : ({})
                }

                anchors.top: head.bottom
                anchors.topMargin: 14
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 24
                anchors.rightMargin: 24
                height: Object.keys(copy).length > 0 ? 70 : 0
                visible: height > 0

                Rectangle {
                    width: parent.width
                    height: 60
                    radius: 10
                    color: HaloTheme.palette.successTint
                    border.width: 1
                    border.color: HaloTheme.palette.successStroke

                    QualityMedal {
                        x: 14
                        anchors.verticalCenter: parent.verticalCenter
                        plate: savedCopy.copy.plate || ""
                        tag: savedCopy.copy.tag || ""
                        finish: savedCopy.copy.finish || "plain"
                        size: QualityMedal.Size.Small
                    }

                    Column {
                        x: 130
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 3

                        Label {
                            text: qsTr("Saved on this device")
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }

                        MonoLabel {
                            text: savedCopy.copy.meta || ""
                        }
                    }

                    Button {
                        anchors.right: parent.right
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        kind: Button.Kind.Accent
                        iconName: "play"
                        text: qsTr("Play")
                        onClicked: root.playSavedRequested(savedCopy.copy.jobId)
                    }
                }
            }

        // Some or all add-ons did not answer.
        Item {
            id: banner

            readonly property bool nothingAnswered: root.model.answeredAddons === 0

            anchors.top: savedCopy.bottom
            anchors.topMargin: 8
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: 24
            anchors.rightMargin: 24
            visible: !root.model.loading && root.model.failedAddons > 0
            height: visible ? bar.height : 0

            InfoBar {
                id: bar

                width: parent.width
                title: banner.nothingAnswered
                    ? qsTr("Nothing could be reached")
                    : (root.model.failedAddons === 1 ? qsTr("1 add-on did not answer")
                                                     : qsTr("%1 add-ons did not answer").arg(root.model.failedAddons))
                message: banner.nothingAnswered
                    ? qsTr("Halo could not reach any add-on. A copy saved on this device still plays without a connection.")
                    : qsTr("Showing what the other %1 returned. Some sources may be missing.").arg(
                          root.model.answeredAddons === 1 ? qsTr("add-on") : qsTr("%1 add-ons").arg(root.model.answeredAddons))

                Button {
                    text: qsTr("Ask them again")
                    onClicked: root.model.retry()
                }
            }
        }

        ListView {
            id: list

            anchors.top: banner.bottom
            anchors.topMargin: 4
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: 24
            anchors.rightMargin: 24
            clip: true
            spacing: 10
            model: root.model.entries

            // How the list was built: who answered, what came back, how it was chosen.
            footer: Column {
                id: built

                property bool open: false
                // Sources per add-on, in the order the add-ons first appear.
                readonly property var providers: {
                    const names = []
                    const counts = {}
                    for (const entry of root.model.entries) {
                        if (counts[entry.provider] === undefined) {
                            counts[entry.provider] = 0
                            names.push(entry.provider)
                        }
                        counts[entry.provider] += 1
                    }
                    return names.map(name => ({ name: name, count: counts[name] }))
                }

                width: list.width
                spacing: 8
                visible: root.model.entries.length > 0
                topPadding: 8
                bottomPadding: 12

                LinkButton {
                    text: built.open ? qsTr("Hide how this list was built") : qsTr("How this list was built")
                    onClicked: built.open = !built.open
                }

                Column {
                    visible: built.open
                    width: parent.width
                    spacing: 6

                    MonoLabel {
                        text: qsTr("PROVIDERS")
                        color: HaloTheme.palette.textTertiary
                    }

                    Repeater {
                        model: built.providers

                        Label {
                            required property var modelData

                            text: modelData.name + "  ·  " + (modelData.count === 1 ? qsTr("1 source") : qsTr("%1 sources").arg(modelData.count))
                            font.pixelSize: 13
                        }
                    }

                    MonoLabel {
                        text: qsTr("QUALITY MIX")
                        color: HaloTheme.palette.textTertiary
                    }

                    Label {
                        text: qsTr("4K %1  ·  Full HD %2  ·  HD %3").arg(root.model.filterCounts[1]).arg(root.model.filterCounts[2]).arg(root.model.filterCounts[3])
                        font.pixelSize: 13
                    }

                    MonoLabel {
                        text: qsTr("HOW HALO CHOSE")
                        color: HaloTheme.palette.textTertiary
                    }

                    Label {
                        width: parent.width
                        wrapMode: Text.WordWrap
                        text: qsTr("Best quality first, then how soon it starts (already cached before it has to download), then how well the file fits your connection and screen.")
                        font.pixelSize: 13
                        color: HaloTheme.palette.textSecondary
                    }
                }
            }

            delegate: Rectangle {
                id: card

                required property var modelData
                property bool expanded: false
                readonly property var details: modelData.details

                width: list.width
                height: cardColumn.height + 24
                radius: 10
                color: hover.hovered ? HaloTheme.palette.subtleHover : HaloTheme.palette.cardFill
                border.width: 1
                border.color: modelData.best ? HaloTheme.palette.accent : HaloTheme.palette.cardStroke

                HoverHandler {
                    id: hover
                }

                TapHandler {
                    onTapped: root.sourceChosen(card.modelData, root.model.subject)
                }

                Column {
                    id: cardColumn

                    x: 14
                    y: 12
                    width: parent.width - 28
                    spacing: 6

                    Row {
                        spacing: 10

                        QualityMedal {
                            anchors.verticalCenter: parent.verticalCenter
                            plate: card.modelData.plate
                            tag: card.modelData.tag
                            finish: card.modelData.finish
                            size: QualityMedal.Size.Small
                        }

                        MonoLabel {
                            anchors.verticalCenter: parent.verticalCenter
                            text: card.modelData.meta
                        }

                        IconButton {
                            anchors.verticalCenter: parent.verticalCenter
                            controlSize: 24
                            iconSize: 14
                            quiet: true
                            iconName: "downloads"
                            Accessible.name: qsTr("Download")
                            onClicked: root.saveRequested(card.modelData, root.model.subject)
                        }

                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: card.modelData.best
                            text: qsTr("BEST FOR THIS DEVICE")
                            font.pixelSize: 10
                            font.weight: Font.Bold
                            color: HaloTheme.palette.accent
                        }
                    }

                    Label {
                        width: parent.width
                        elide: Text.ElideMiddle
                        text: card.modelData.file
                        font.family: HaloTheme.monoFamily
                        font.pixelSize: 12
                    }

                    Row {
                        spacing: 8

                        Label {
                            text: card.modelData.status
                            font.pixelSize: 12
                            color: card.modelData.instant ? HaloTheme.palette.success : HaloTheme.palette.textSecondary
                        }

                        Label {
                            text: "· " + card.modelData.provider
                            font.pixelSize: 12
                            color: HaloTheme.palette.textSecondary
                        }
                    }

                    Label {
                        visible: card.modelData.warning.length > 0
                        text: card.modelData.warning
                        font.pixelSize: 12
                        color: HaloTheme.palette.caution
                    }

                    // What the release says about itself, and what it asks of the line.
                    LinkButton {
                        text: card.expanded ? qsTr("Hide details") : qsTr("Details")
                        onClicked: card.expanded = !card.expanded
                    }

                    Column {
                        visible: card.expanded
                        width: parent.width
                        spacing: 6

                        Repeater {
                            model: card.details.rows

                            Row {
                                id: fact

                                required property var modelData

                                spacing: 12

                                MonoLabel {
                                    width: 84
                                    text: fact.modelData.label.toUpperCase()
                                    color: HaloTheme.palette.textTertiary
                                }

                                Label {
                                    width: cardColumn.width - 96
                                    wrapMode: Text.WordWrap
                                    text: fact.modelData.value
                                    font.pixelSize: 13
                                }
                            }
                        }

                        Row {
                            spacing: 12

                            MonoLabel {
                                width: 84
                                text: qsTr("FROM")
                                color: HaloTheme.palette.textTertiary
                            }

                            Label {
                                text: card.modelData.provider + (card.details.cacheLabel.length > 0 ? "  ·  " + card.details.cacheLabel : "")
                                font.pixelSize: 13
                                color: card.details.cacheGood ? HaloTheme.palette.success : HaloTheme.palette.textPrimary
                            }
                        }

                        Row {
                            visible: card.details.bandwidth.length > 0
                            spacing: 12

                            MonoLabel {
                                width: 84
                                text: qsTr("BANDWIDTH")
                                color: HaloTheme.palette.textTertiary
                            }

                            Label {
                                text: card.details.bandwidth + (card.details.bandwidthNote.length > 0 ? "  ·  " + card.details.bandwidthNote : "")
                                font.pixelSize: 13
                            }
                        }

                        Rectangle {
                            visible: card.details.bandwidthFraction > 0
                            width: parent.width
                            height: 4
                            radius: 2
                            color: HaloTheme.palette.controlStrongStroke

                            Rectangle {
                                width: parent.width * card.details.bandwidthFraction
                                height: parent.height
                                radius: 2
                                color: card.modelData.warning.length > 0 ? HaloTheme.palette.caution : HaloTheme.palette.accent
                            }
                        }

                        Button {
                            text: qsTr("Copy file name")
                            iconName: "copy"
                            onClicked: root.copyRequested(card.modelData.file)
                        }
                    }
                }
            }
        }
    }
}
