pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// What a release says about itself and what it asks of the line: the full
// file name, any warning, the facts as cells split by hairlines (the divider
// showing through 1 px gaps between cells drawn in the sheet's ground), then
// the actions.
Column {
    id: root

    /// One entry of `SourcesModel.listing`.
    required property var source
    /// The pick has its own Save on the card, so its details carry none.
    property bool showSave: true
    property var saveState: ({})
    /// What was just copied from here: "link", "file" or nothing.
    property string copied: ""

    signal saveClicked
    /// `what` is "link" (the stream's address) or "file" (its file name).
    signal copyClicked(string what)

    readonly property var facts: source.details || ({})
    readonly property bool hasBandwidth: (facts.bandwidth || "").length > 0
    // Two cells to a line; the From cell, always last, takes the whole line
    // when it is the odd one out.
    readonly property var lines: {
        const cells = (facts.rows || []).map(row => ({ label: row.label.toUpperCase(), value: row.value, from: false }))
        cells.push({ label: qsTr("FROM"), value: facts.provider || source.provider || "", from: true })
        const paired = []
        for (let index = 0; index < cells.length; index += 2)
            paired.push(cells.slice(index, index + 2))
        return paired
    }

    // The box's 1 px stroke leaves this much rounding to the cells at its corners.
    readonly property real cellRadius: 7

    spacing: 12

    // Two lines at most; the whole name is in the tooltip and one click away in Copy.
    AppText {
        id: fileName

        width: parent.width
        wrapMode: Text.Wrap
        maximumLineCount: 2
        elide: Text.ElideRight
        text: root.source.file || ""
        color: HaloTheme.palette.textTertiary
        font.family: HaloTheme.monoFamily
        font.pixelSize: 12
        lineHeightMode: Text.FixedHeight
        lineHeight: 18
        textFormat: Text.PlainText

        HoverHandler {
            id: fileHover
        }

        ToolTip {
            visible: fileHover.hovered && fileName.text.length > 0
            text: fileName.text
        }
    }

    Row {
        visible: (root.source.warning || "").length > 0
        width: parent.width
        spacing: 7

        Icon {
            anchors.verticalCenter: parent.verticalCenter
            name: "warning"
            size: 13
            color: HaloTheme.palette.caution
        }

        AppText {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - 13 - 7
            wrapMode: Text.Wrap
            text: root.source.warning || ""
            color: HaloTheme.palette.caution
            font.family: HaloTheme.sansFamily
            font.pixelSize: 13
            textFormat: Text.PlainText
        }
    }

    // A cell knows how tall its own text makes it, so a line can take the taller.
    component FactCell: Rectangle {
        property real naturalHeight: 0
    }

    component FactLabel: AppText {
        color: HaloTheme.palette.textQuaternary
        font.family: HaloTheme.monoFamily
        font.pixelSize: 11
        font.letterSpacing: 1.1
        textFormat: Text.PlainText
    }

    // The facts.
    Rectangle {
        width: parent.width
        height: factColumn.height + 2
        radius: 8
        color: HaloTheme.palette.divider

        Column {
            id: factColumn

            x: 1
            y: 1
            width: parent.width - 2
            spacing: 1

            Repeater {
                model: root.lines

                Row {
                    id: line

                    required property var modelData
                    required property int index

                    readonly property bool first: index === 0
                    readonly property bool last: index === root.lines.length - 1 && !root.hasBandwidth
                    // A line is as tall as its taller cell, as a grid row is.
                    readonly property real lineHeight: {
                        let tallest = 0
                        for (let cellIndex = 0; cellIndex < cellRepeater.count; ++cellIndex) {
                            const item = cellRepeater.itemAt(cellIndex) as FactCell
                            if (item)
                                tallest = Math.max(tallest, item.naturalHeight)
                        }
                        return tallest
                    }

                    width: factColumn.width
                    spacing: 1

                    Repeater {
                        id: cellRepeater

                        model: line.modelData

                        FactCell {
                            id: cell

                            required property var modelData
                            required property int index

                            readonly property bool alone: line.modelData.length === 1
                            readonly property bool leftEdge: index === 0
                            readonly property bool rightEdge: alone || index === 1

                            naturalHeight: cellText.height + 21
                            width: alone ? line.width : (line.width - 1) / 2
                            height: Math.max(naturalHeight, line.lineHeight)
                            color: HaloTheme.palette.window
                            topLeftRadius: line.first && leftEdge ? root.cellRadius : 0
                            topRightRadius: line.first && rightEdge ? root.cellRadius : 0
                            bottomLeftRadius: line.last && leftEdge ? root.cellRadius : 0
                            bottomRightRadius: line.last && rightEdge ? root.cellRadius : 0

                            Column {
                                id: cellText

                                x: 12
                                y: 10
                                width: parent.width - 24
                                spacing: 4

                                FactLabel {
                                    text: cell.modelData.label
                                }

                                AppText {
                                    visible: !cell.modelData.from
                                    width: parent.width
                                    elide: Text.ElideRight
                                    text: cell.modelData.value
                                    color: HaloTheme.palette.textPrimary
                                    font.family: HaloTheme.sansFamily
                                    font.pixelSize: 14
                                    font.weight: Font.Medium
                                    textFormat: Text.PlainText
                                }

                                // Who offers it, and whether their cache already has it.
                                Row {
                                    visible: cell.modelData.from
                                    spacing: 8

                                    AppText {
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: Math.min(implicitWidth, cellText.width - (cache.visible ? cache.width + 8 : 0))
                                        elide: Text.ElideRight
                                        text: cell.modelData.value
                                        color: HaloTheme.palette.textPrimary
                                        font.family: HaloTheme.sansFamily
                                        font.pixelSize: 14
                                        font.weight: Font.Medium
                                        textFormat: Text.PlainText
                                    }

                                    Row {
                                        id: cache

                                        readonly property color tone: root.facts.cacheGood ? HaloTheme.palette.success
                                                                                           : HaloTheme.palette.textTertiary

                                        visible: (root.facts.cacheLabel || "").length > 0
                                        anchors.verticalCenter: parent.verticalCenter
                                        spacing: 6

                                        Rectangle {
                                            anchors.verticalCenter: parent.verticalCenter
                                            width: 6
                                            height: 6
                                            radius: 3
                                            color: cache.tone
                                        }

                                        AppText {
                                            anchors.verticalCenter: parent.verticalCenter
                                            text: root.facts.cacheLabel || ""
                                            color: cache.tone
                                            font.family: HaloTheme.sansFamily
                                            font.pixelSize: 12
                                            textFormat: Text.PlainText
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Bandwidth, measured against the viewer's own line.
            Rectangle {
                visible: root.hasBandwidth
                width: parent.width
                height: bandwidthColumn.height + 21
                color: HaloTheme.palette.window
                topLeftRadius: root.lines.length === 0 ? root.cellRadius : 0
                topRightRadius: topLeftRadius
                bottomLeftRadius: root.cellRadius
                bottomRightRadius: root.cellRadius

                Column {
                    id: bandwidthColumn

                    x: 12
                    y: 10
                    width: parent.width - 24
                    spacing: 4

                    FactLabel {
                        text: qsTr("BANDWIDTH")
                    }

                    Item {
                        width: parent.width
                        height: Math.max(bandwidthLabel.height, bandwidthNote.height)

                        AppText {
                            id: bandwidthLabel

                            anchors.verticalCenter: parent.verticalCenter
                            text: root.facts.bandwidth || ""
                            color: HaloTheme.palette.textPrimary
                            font.family: HaloTheme.monoFamily
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            textFormat: Text.PlainText
                        }

                        AppText {
                            id: bandwidthNote

                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.min(implicitWidth, parent.width - bandwidthLabel.width - 8)
                            horizontalAlignment: Text.AlignRight
                            elide: Text.ElideRight
                            visible: text.length > 0
                            text: root.facts.bandwidthNote || ""
                            color: HaloTheme.palette.textTertiary
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 12
                            textFormat: Text.PlainText
                        }
                    }

                    // More than the line can carry: the bar takes the warning's colour.
                    Item {
                        visible: (root.facts.bandwidthFraction || 0) > 0
                        width: parent.width
                        height: 8

                        Rectangle {
                            y: 4
                            width: parent.width
                            height: 4
                            radius: 2
                            color: HaloTheme.palette.controlStrongStroke

                            Rectangle {
                                width: parent.width * Math.min(1, Math.max(0, root.facts.bandwidthFraction || 0))
                                height: parent.height
                                radius: 2
                                color: (root.source.warning || "").length > 0 ? HaloTheme.palette.caution : HaloTheme.palette.accent
                            }
                        }
                    }
                }
            }
        }
    }

    Row {
        spacing: 8

        SourceSaveButton {
            visible: root.showSave && (root.source.url || "").length > 0
            saveState: root.saveState
            onClicked: root.saveClicked()
        }

        // The address the player opens, for another player or a download manager.
        CopyButton {
            visible: (root.source.url || "").length > 0
            label: qsTr("Copy link")
            done: root.copied === "link"
            onClicked: root.copyClicked("link")
        }

        CopyButton {
            visible: (root.source.file || "").length > 0
            label: qsTr("Copy file name")
            done: root.copied === "file"
            onClicked: root.copyClicked("file")
        }
    }

    // Copying is the quiet action: no fill until the pointer is over it.
    component CopyButton: T.AbstractButton {
        id: copyButton

        required property string label
        property bool done: false

        height: 34
        width: copyRow.implicitWidth + 24
        focusPolicy: Qt.TabFocus
        hoverEnabled: true
        text: done ? qsTr("Copied") : label
        Accessible.name: text

        background: Rectangle {
            radius: 4
            color: copyButton.hovered || copyButton.down ? HaloTheme.palette.controlFill : "transparent"

            FocusRing {
                visible: copyButton.visualFocus
            }
        }

        contentItem: Item {
            opacity: copyButton.down ? 0.7 : 1

            Row {
                id: copyRow

                readonly property color ink: copyButton.hovered || copyButton.down ? HaloTheme.palette.textPrimary
                                                                                   : HaloTheme.palette.textSecondary

                anchors.centerIn: parent
                spacing: 8

                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    name: copyButton.done ? "check" : "copy"
                    size: 12
                    color: copyRow.ink
                }

                AppText {
                    anchors.verticalCenter: parent.verticalCenter
                    text: copyButton.text
                    color: copyRow.ink
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 14
                    textFormat: Text.PlainText
                    PixelAlign.enabled: true
                    PixelAlign.baseline: true
                }
            }
        }
    }
}
