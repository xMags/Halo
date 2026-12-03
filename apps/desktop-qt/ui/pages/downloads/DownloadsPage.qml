pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// The videos saved on this device: one row each with its state, progress and
// the actions that make sense for it. Downloads belong to the signed-in
// account.
Item {
    id: root

    required property DownloadsModel model
    required property Breakpoints breakpoints
    required property PlaybackSession playback
    required property Navigator navigator

    readonly property real gutter: breakpoints.gutter

    function sizeText(bytes) {
        if (bytes <= 0)
            return ""
        const gib = bytes / (1024 * 1024 * 1024)
        return gib >= 1 ? gib.toFixed(gib >= 10 ? 1 : 2) + " GB" : Math.round(bytes / (1024 * 1024)) + " MB"
    }

    function speedText(bytesPerSecond) {
        return bytesPerSecond > 0 ? (bytesPerSecond / (1024 * 1024)).toFixed(1) + " MB/s" : ""
    }

    function play(jobId) {
        const file = model.fileOf(jobId)
        if (file.length === 0)
            return
        playback.start(model.subjectOf(jobId), { url: file, subtitle: model.subtitleOf(jobId) })
        navigator.push({ name: "player" })
    }

    SectionHeader {
        id: head

        width: parent.width
        title: qsTr("Downloads")
        gutter: root.gutter
    }

    Label {
        anchors.centerIn: parent
        visible: root.model.count === 0
        text: qsTr("Nothing saved on this device yet. Choose \"Download\" on a source to watch it offline.")
        color: HaloTheme.palette.textSecondary
    }

    ListView {
        anchors.top: head.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.gutter
        anchors.rightMargin: root.gutter
        clip: true
        spacing: 10
        model: root.model

        delegate: Rectangle {
            id: row

            required property string jobId
            required property string title
            required property string subtitle
            required property string poster
            required property string status
            required property double progress
            required property double size
            required property double speed
            required property string failure
            required property bool canPlay
            required property bool canRetry

            width: ListView.view.width
            height: 96
            radius: 10
            color: HaloTheme.palette.cardFill
            border.width: 1
            border.color: HaloTheme.palette.cardStroke

            ArtImage {
                x: 10
                y: 10
                width: 52
                height: 76
                radius: 6
                source: row.poster
                label: ""
            }

            Column {
                x: 76
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - 76 - 220
                spacing: 4

                Label {
                    width: parent.width
                    elide: Text.ElideRight
                    text: row.title
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }

                Label {
                    width: parent.width
                    visible: text.length > 0
                    elide: Text.ElideRight
                    text: row.subtitle
                    font.pixelSize: 12
                    color: HaloTheme.palette.textSecondary
                }

                MonoLabel {
                    width: parent.width
                    elide: Text.ElideRight
                    color: row.status === "failed" ? HaloTheme.palette.critical : HaloTheme.palette.textSecondary
                    text: {
                        switch (row.status) {
                        case "queued":
                            return qsTr("QUEUED")
                        case "downloading":
                            return [Math.round(row.progress * 100) + "%", root.sizeText(row.size), root.speedText(row.speed)]
                                .filter(t => t.length > 0).join("  ·  ")
                        case "paused":
                            return qsTr("PAUSED  ·  %1%").arg(Math.round(row.progress * 100))
                        case "done":
                            return qsTr("ON THIS DEVICE  ·  %1").arg(root.sizeText(row.size))
                        default:
                            return row.failure
                        }
                    }
                }

                Rectangle {
                    width: parent.width
                    height: 3
                    radius: 1.5
                    visible: row.status === "downloading" || row.status === "paused"
                    color: HaloTheme.palette.controlStrongStroke

                    Rectangle {
                        width: parent.width * row.progress
                        height: parent.height
                        radius: 1.5
                        color: HaloTheme.palette.accent
                    }
                }
            }

            Row {
                anchors.right: parent.right
                anchors.rightMargin: 14
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8

                IconButton {
                    visible: row.canPlay
                    controlSize: 36
                    iconName: "play"
                    Accessible.name: qsTr("Play")
                    onClicked: root.play(row.jobId)
                }

                IconButton {
                    visible: row.status === "downloading" || row.status === "queued"
                    controlSize: 36
                    iconName: "pause"
                    Accessible.name: qsTr("Pause")
                    onClicked: root.model.pause(row.jobId)
                }

                IconButton {
                    visible: row.status === "paused" || row.canRetry
                    controlSize: 36
                    iconName: row.status === "paused" ? "resume" : "retry"
                    Accessible.name: row.status === "paused" ? qsTr("Resume") : qsTr("Try again")
                    onClicked: root.model.resume(row.jobId)
                }

                IconButton {
                    controlSize: 36
                    iconName: "folder"
                    Accessible.name: qsTr("Show in folder")
                    onClicked: root.model.showInFolder(row.jobId)
                }

                // Delete is always red, with a trash can.
                IconButton {
                    controlSize: 36
                    danger: true
                    iconName: "delete"
                    Accessible.name: qsTr("Delete")
                    onClicked: root.model.remove(row.jobId)
                }
            }
        }
    }
}
