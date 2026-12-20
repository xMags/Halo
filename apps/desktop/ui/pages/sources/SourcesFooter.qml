pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The sources sheet's footer: behind "How this list was built", who
// answered, what quality came back, and the settings that chose the pick.
Rectangle {
    id: root

    required property SourcesModel model
    property bool open: false

    signal editPlayback

    implicitHeight: column.implicitHeight
    color: HaloTheme.palette.cardFill

    Rectangle {
        width: parent.width
        height: PixelAlign.hairline
        PixelAlign.enabled: true
        color: HaloTheme.palette.divider
    }

    component ColumnTitle: AppText {
        bottomPadding: 10
        color: HaloTheme.palette.textQuaternary
        font.family: HaloTheme.sansFamily
        font.pixelSize: 13
        textFormat: Text.PlainText
    }

    Column {
        id: column

        width: parent.width

        T.AbstractButton {
            id: toggle

            width: parent.width
            height: toggleText.height + 26
            focusPolicy: Qt.TabFocus
            hoverEnabled: true
            text: qsTr("How this list was built")
            Accessible.name: text
            onClicked: root.open = !root.open

            background: Rectangle {
                color: toggle.hovered || toggle.down ? HaloTheme.palette.controlHover : "transparent"

                FocusRing {
                    anchors.margins: 2
                    controlRadius: 0
                    visible: toggle.visualFocus
                }
            }

            contentItem: Item {
                opacity: toggle.down ? 0.7 : 1

                AppText {
                    id: toggleText

                    x: 32
                    anchors.verticalCenter: parent.verticalCenter
                    text: toggle.text
                    color: HaloTheme.palette.accent
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 14
                    textFormat: Text.PlainText
                    PixelAlign.enabled: true
                    PixelAlign.baseline: true
                }

                // Points down while open.
                Icon {
                    x: parent.width - 32 - 14 + 1
                    anchors.verticalCenter: parent.verticalCenter
                    name: root.open ? "chevronDown" : "chevronUp"
                    size: 12
                    color: HaloTheme.palette.accent
                }
            }
        }

        Item {
            id: info

            readonly property real columnWidth: (width - 64 - 2 * 28) / 3

            visible: root.open
            width: parent.width
            height: visible ? Math.max(providers.height, quality.height, rules.height) + 4 + 22 : 0

            Column {
                id: providers

                x: 32
                y: 4
                width: info.columnWidth

                ColumnTitle {
                    text: qsTr("Providers")
                }

                Repeater {
                    model: root.model.providers

                    Item {
                        id: provider

                        required property var modelData

                        width: providers.width
                        height: Math.max(providerName.height, providerValue.height) + 8

                        Rectangle {
                            y: (parent.height - 8 - height) / 2
                            width: 6
                            height: 6
                            radius: 3
                            color: provider.modelData.answered ? HaloTheme.palette.success : HaloTheme.palette.critical
                        }

                        AppText {
                            id: providerName

                            x: 14
                            y: (parent.height - 8 - height) / 2
                            width: parent.width - x - providerValue.width - 8
                            elide: Text.ElideRight
                            text: provider.modelData.name
                            color: HaloTheme.palette.textSecondary
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 14
                            textFormat: Text.PlainText
                        }

                        AppText {
                            id: providerValue

                            anchors.right: parent.right
                            y: (parent.height - 8 - height) / 2
                            text: provider.modelData.value
                            color: HaloTheme.palette.textQuaternary
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 13
                            textFormat: Text.PlainText
                        }
                    }
                }
            }

            Column {
                id: quality

                x: 32 + info.columnWidth + 28
                y: 4
                width: info.columnWidth

                ColumnTitle {
                    text: qsTr("Quality mix")
                }

                Repeater {
                    model: root.model.qualityMix

                    Item {
                        id: share

                        required property var modelData

                        width: quality.width
                        height: Math.max(shareLabel.height, shareCount.height) + 9

                        AppText {
                            id: shareLabel

                            y: (parent.height - 9 - height) / 2
                            width: 52
                            text: share.modelData.label
                            color: HaloTheme.palette.textSecondary
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 14
                            textFormat: Text.PlainText
                        }

                        Rectangle {
                            x: 52 + 10
                            y: Math.round((parent.height - 9 - height) / 2)
                            width: parent.width - x - shareCount.width - 10
                            height: 3
                            radius: 1.5
                            color: HaloTheme.palette.subtleHover

                            Rectangle {
                                width: parent.width * Math.min(1, Math.max(0, share.modelData.share))
                                height: parent.height
                                radius: 1.5
                                color: share.modelData.tier === 0 ? HaloTheme.palette.accent
                                       : (share.modelData.tier === 1 ? HaloTheme.palette.chartDim
                                                                     : HaloTheme.palette.textQuaternary)
                            }
                        }

                        AppText {
                            id: shareCount

                            anchors.right: parent.right
                            y: (parent.height - 9 - height) / 2
                            text: String(share.modelData.count)
                            color: HaloTheme.palette.textQuaternary
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 13
                            textFormat: Text.PlainText
                        }
                    }
                }
            }

            Column {
                id: rules

                x: 32 + 2 * (info.columnWidth + 28)
                y: 4
                width: info.columnWidth

                ColumnTitle {
                    text: qsTr("How Halo chose")
                }

                Repeater {
                    model: root.model.pickerRules

                    Item {
                        id: rule

                        required property var modelData

                        width: rules.width
                        height: Math.max(ruleName.height, ruleValue.height) + 7

                        AppText {
                            id: ruleName

                            width: parent.width - ruleValue.width - 12
                            wrapMode: Text.Wrap
                            text: rule.modelData.name
                            color: HaloTheme.palette.textSecondary
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 14
                            textFormat: Text.PlainText
                        }

                        AppText {
                            id: ruleValue

                            anchors.right: parent.right
                            text: rule.modelData.value
                            color: HaloTheme.palette.textPrimary
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 14
                            textFormat: Text.PlainText
                        }
                    }
                }

                Item {
                    width: 1
                    height: 6
                }

                T.AbstractButton {
                    id: edit

                    width: editText.implicitWidth
                    height: editText.implicitHeight
                    focusPolicy: Qt.TabFocus
                    hoverEnabled: true
                    text: qsTr("Change these in Playback")
                    Accessible.name: text
                    onClicked: root.editPlayback()

                    background: Rectangle {
                        radius: 4
                        color: edit.hovered || edit.down ? HaloTheme.palette.controlHover : "transparent"

                        FocusRing {
                            visible: edit.visualFocus
                        }
                    }

                    contentItem: AppText {
                        id: editText

                        opacity: edit.down ? 0.7 : 1
                        text: edit.text
                        color: HaloTheme.palette.accent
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
}
