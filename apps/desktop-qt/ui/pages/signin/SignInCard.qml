pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import Halo.App
import Halo.Ui

// The card of the sign-in page: dark frosted glass with the brand, the
// headline and, below, whatever the current step offers.
Rectangle {
    id: root

    required property SignInController controller

    readonly property int step: controller.step
    readonly property string accent: "#60cdff"

    height: column.implicitHeight + 56
    radius: 28
    border.width: 1
    border.color: "#1affffff"
    gradient: Gradient {
        GradientStop {
            position: 0
            color: "#c71a1c23"
        }
        GradientStop {
            position: 1
            color: "#d6121419"
        }
    }
    layer.enabled: true
    layer.effect: MultiEffect {
        autoPaddingEnabled: true
        shadowEnabled: true
        shadowColor: "#8c000000"
        shadowBlur: 1
        shadowVerticalOffset: 40
        blurMax: 90
    }

    Column {
        id: column

        x: 34
        y: 32
        width: parent.width - 68

        // The brand line.
        Item {
            width: parent.width
            height: 16

            Row {
                spacing: 8
                anchors.verticalCenter: parent.verticalCenter

                HaloMark {
                    anchors.verticalCenter: parent.verticalCenter
                    size: 16
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "HALO"
                    color: "#ffffff"
                    font.family: HaloTheme.monoFamily
                    font.pixelSize: 11
                    font.weight: Font.Medium
                    font.letterSpacing: 1.54
                }
            }

            Text {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                text: "MEDIA CENTER"
                color: "#9effffff"
                font.family: HaloTheme.monoFamily
                font.pixelSize: 11
                font.weight: Font.Medium
                font.letterSpacing: 1.54
            }
        }

        Item {
            width: 1
            height: 32
        }

        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            textFormat: Text.StyledText
            text: qsTr("Your shows,<br><span style=\"color:%1; font-style:italic; font-weight:700\">everywhere.</span>").arg(root.accent)
            color: "#ffffff"
            font.family: HaloTheme.displayFamily
            font.pixelSize: 52
            font.weight: Font.ExtraBold
            font.letterSpacing: -1.8
            lineHeightMode: Text.FixedHeight
            lineHeight: 53
        }

        // The tagline and feature chips: left out of the forms, whose fields
        // need the room.
        Column {
            width: parent.width
            visible: root.step !== SignInController.Custom && root.step !== SignInController.Local

            Item {
                width: 1
                height: 16
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(parent.width, 304)
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: qsTr("Stream your addons, download for later, pick up on any device.")
                color: "#ccffffff"
                font.family: HaloTheme.monoFamily
                font.pixelSize: 14
                lineHeight: 1.65
            }

            Item {
                width: 1
                height: 20
            }

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 8

                Repeater {
                    model: [
                        { label: qsTr("Addons"), icon: "plugin" },
                        { label: qsTr("Downloads"), icon: "downloads" },
                        { label: qsTr("Subtitles"), icon: "captions" },
                        { label: qsTr("Sync"), icon: "sync" }
                    ]

                    Rectangle {
                        id: chipBox

                        required property var modelData

                        width: chipRow.implicitWidth + 22
                        height: 28
                        radius: 14
                        color: "#0bffffff"
                        border.width: 1
                        border.color: "#1affffff"

                        Row {
                            id: chipRow

                            anchors.centerIn: parent
                            spacing: 6

                            Icon {
                                anchors.verticalCenter: parent.verticalCenter
                                name: chipBox.modelData.icon
                                size: 14
                                color: root.accent
                            }

                            Label {
                                anchors.verticalCenter: parent.verticalCenter
                                text: chipBox.modelData.label
                                font.pixelSize: 13
                                color: "#ccffffff"
                            }
                        }
                    }
                }
            }
        }

        Item {
            width: 1
            height: 32
        }

        SignInSteps {
            width: parent.width
            controller: root.controller
        }

        Item {
            width: 1
            height: 24
        }

        Rectangle {
            width: parent.width
            height: 1
            color: "#12ffffff"
        }

        // The foot.
        Item {
            width: parent.width
            height: 27

            Text {
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                text: "© 2026 LAST PROJECTS & SHY"
                textFormat: Text.PlainText
                color: "#9effffff"
                font.family: HaloTheme.monoFamily
                font.pixelSize: 11
                font.weight: Font.Medium
                font.letterSpacing: 1.54
            }

            MouseArea {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                width: helpText.implicitWidth
                height: helpText.implicitHeight
                cursorShape: Qt.PointingHandCursor
                onClicked: root.controller.openHelp()

                Text {
                    id: helpText

                    text: "NEED HELP?"
                    color: root.accent
                    font.family: HaloTheme.monoFamily
                    font.pixelSize: 11
                    font.weight: Font.Medium
                    font.letterSpacing: 1.54
                }
            }
        }
    }
}
