pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// One source in the sheet's list: the whole row plays, the chevron opens
// its details. Only the row the video's download came from wears its state.
Item {
    id: root

    required property var source
    required property var saveState
    property bool expanded: false
    /// The keyboard's current row, outlined in the accent.
    property bool selected: false
    /// What was just copied from this card: "link", "file" or nothing.
    property string copied: ""

    signal play
    signal toggleDetails
    signal save
    signal copy(string what)
    /// The row or its chevron took the keyboard focus.
    signal focused

    readonly property string phase: saveState.state || "ready"

    height: card.height + 6

    Rectangle {
        id: card

        width: parent.width
        height: cardColumn.height + 2
        radius: 10
        color: HaloTheme.palette.cardFill
        border.width: PixelAlign.grid.pixels(1)
        PixelAlign.enabled: true
        border.color: HaloTheme.palette.cardStroke

        Column {
            id: cardColumn

            x: 1
            y: 1
            width: parent.width - 2

            Item {
                width: parent.width
                height: main.height

                T.AbstractButton {
                    id: main

                    // The plate says nothing when the release named no quality.
                    readonly property string medalWords: root.source.plate && root.source.plate !== "Other"
                        ? [root.source.plate, root.source.tag || ""].filter(part => part.length > 0).join(" ") : ""

                    width: parent.width - 6 - 36
                    height: Math.max(medal.height, texts.height) + 24
                    focusPolicy: Qt.TabFocus
                    hoverEnabled: true
                    Accessible.name: [qsTr("Play") + (medalWords.length > 0 ? " " + medalWords : ""),
                                      root.source.status || "", root.source.meta || ""]
                                     .filter(part => part.length > 0).join(", ")
                    onClicked: root.play()
                    onActiveFocusChanged: {
                        if (activeFocus)
                            root.focused()
                    }

                    // The inner corners of the card's stroke round the fill.
                    background: Rectangle {
                        color: main.hovered || main.down ? HaloTheme.palette.subtlePressed : "transparent"
                        topLeftRadius: 9
                        bottomLeftRadius: root.expanded ? 0 : 9

                        FocusRing {
                            anchors.margins: 1
                            controlRadius: 8
                            visible: main.visualFocus
                        }
                    }

                    contentItem: Item {
                        opacity: main.down ? 0.8 : 1

                        QualityMedal {
                            id: medal

                            x: 14
                            anchors.verticalCenter: parent.verticalCenter
                            plate: root.source.plate || ""
                            tag: root.source.tag || ""
                            finish: root.source.finish || "plain"
                        }

                        Column {
                            id: texts

                            x: medal.x + medal.width + 14
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - x - 14 - mark.width - 8
                            spacing: 5

                            SourceStatusLine {
                                kind: root.source.statusKind || "cold"
                                label: root.source.status || ""
                            }

                            SourceMetaLine {
                                width: parent.width
                                visible: text.length > 0
                                text: root.source.meta || ""
                            }
                        }

                        Item {
                            id: mark

                            anchors.right: parent.right
                            anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            width: root.phase === "saved" ? 14 : (root.phase === "saving" ? 16 : 0)
                            height: 16

                            Icon {
                                visible: root.phase === "saved"
                                anchors.centerIn: parent
                                name: "check"
                                size: 14
                                color: HaloTheme.palette.success
                                Accessible.name: qsTr("Saved on this device")
                            }

                            ProgressRing {
                                visible: root.phase === "saving"
                                anchors.centerIn: parent
                                size: 16
                                color: HaloTheme.palette.textTertiary
                            }
                        }
                    }

                    ToolTip {
                        visible: main.hovered
                        text: qsTr("Play")
                    }
                }

                SheetIconButton {
                    anchors.right: parent.right
                    anchors.rightMargin: 6
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: root.expanded ? "chevronUp" : "chevronDown"
                    tip: root.expanded ? qsTr("Hide details") : qsTr("Details")
                    Accessible.name: root.expanded ? qsTr("Hide source details") : qsTr("Show source details")
                    onClicked: root.toggleDetails()
                    onActiveFocusChanged: {
                        if (activeFocus)
                            root.focused()
                    }
                }
            }

            Rectangle {
                visible: root.expanded
                width: parent.width
                height: visible ? detailsLoader.height + 14 + 16 : 0
                color: HaloTheme.palette.subtleHover
                bottomLeftRadius: 9
                bottomRightRadius: 9

                Rectangle {
                    width: parent.width
                    height: PixelAlign.hairline
                    PixelAlign.enabled: true
                    color: HaloTheme.palette.divider
                }

                // Built only while open: a list of sources would otherwise
                // build a hidden panel, its fact grid and buttons per row.
                Loader {
                    id: detailsLoader

                    x: 16
                    y: 14
                    width: parent.width - 32
                    active: root.expanded

                    sourceComponent: SourceDetailsPanel {
                        source: root.source
                        saveState: root.saveState
                        copied: root.copied
                        onSaveClicked: root.save()
                        onCopyClicked: what => root.copy(what)
                    }
                }
            }
        }
    }

    Rectangle {
        visible: root.selected
        width: card.width
        height: card.height
        radius: 10
        color: "transparent"
        border.width: PixelAlign.grid.pixels(1)
        PixelAlign.enabled: true
        border.color: HaloTheme.palette.accent
    }
}
