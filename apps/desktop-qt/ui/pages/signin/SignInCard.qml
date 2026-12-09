pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import Halo.App
import Halo.Ui

// The card of the sign-in page: dark frosted glass with the brand, the
// headline and, below, whatever the current step offers.
Item {
    id: root

    required property SignInController controller
    required property AppSession session

    readonly property int step: controller.step
    readonly property string accent: "#60cdff"

    height: column.implicitHeight + 56

    // The glass and its shadow, drawn through a layer on their own: the
    // writing on the card stays out of it, since a layer is sampled again
    // where it lands and at a fractional screen scale that blurs text.
    Rectangle {
        anchors.fill: parent
        radius: 28
        border.width: PixelAlign.grid.pixels(1)
        PixelAlign.enabled: true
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

                AppText {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "HALO"
                    color: "#ffffff"
                    font.family: HaloTheme.monoFamily
                    font.pixelSize: 11
                    font.weight: Font.Medium
                    font.letterSpacing: 1.54
                }
            }

            AppText {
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

        // "Your shows, everywhere.", the second line in the accent. Segoe UI
        // Variable has no italic face (Qt would fall to a thin one), so the
        // line is slanted the way a browser synthesizes an oblique.
        Column {
            width: parent.width

            AppText {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                textFormat: Text.PlainText
                text: qsTr("Your shows,")
                color: "#ffffff"
                font.family: HaloTheme.displayFamily
                font.pixelSize: 52
                font.weight: Font.ExtraBold
                // Segoe UI Variable has no named 800 instance: drive its axis.
                font.variableAxes: ({ "wght": 800 })
                font.letterSpacing: -1.8
                lineHeightMode: Text.FixedHeight
                lineHeight: 53
            }

            AppText {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                textFormat: Text.PlainText
                text: qsTr("everywhere.")
                color: root.accent
                font.family: HaloTheme.displayFamily
                font.pixelSize: 52
                font.weight: Font.Bold
                font.letterSpacing: -1.8
                lineHeightMode: Text.FixedHeight
                lineHeight: 53
                transform: Matrix4x4 {
                    // A 14 degree slant about the line's baseline.
                    readonly property real slant: -0.25
                    readonly property real baseline: 42
                    matrix: Qt.matrix4x4(1, slant, 0, -slant * baseline,
                                         0, 1, 0, 0,
                                         0, 0, 1, 0,
                                         0, 0, 0, 1)
                }
            }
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

            AppText {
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
                        border.width: PixelAlign.grid.pixels(1)
                        PixelAlign.enabled: true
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
            session: root.session
        }

        Item {
            width: 1
            height: 24
        }

        Rectangle {
            width: parent.width
            height: PixelAlign.hairline
            PixelAlign.enabled: true
            color: "#12ffffff"
        }

        // The foot.
        Item {
            width: parent.width
            height: 27

            AppText {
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

                AppText {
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
