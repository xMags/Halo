pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import Halo.App
import Halo.Ui

// What lies behind the sign-in card: a real backdrop, blurred and dimmed,
// slowly crossfading between three, under a shade and two ambient glows.
Item {
    id: root

    readonly property var backdrops: ["tt15239678", "tt2543164", "tt1877830"]

    Rectangle {
        anchors.fill: parent
        color: "#0b0c10"
    }

    Item {
        anchors.fill: parent
        clip: true

        Repeater {
            model: root.backdrops

            Image {
                id: backdrop

                required property string modelData
                required property int index

                anchors.fill: parent
                anchors.margins: -60
                source: "https://images.metahub.space/background/medium/" + modelData + "/img"
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                opacity: status === Image.Ready && fader.shown === index ? 1 : 0
                layer.enabled: true
                layer.effect: MultiEffect {
                    blurEnabled: true
                    blur: 1
                    blurMax: 32
                    saturation: -0.5
                    brightness: -0.58
                }

                Behavior on opacity {
                    NumberAnimation {
                        duration: 1800
                    }
                }
            }
        }

        Timer {
            id: fader

            property int shown: 0

            interval: 9000
            repeat: true
            running: true
            onTriggered: shown = (shown + 1) % root.backdrops.length
        }
    }

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            orientation: Gradient.Horizontal

            GradientStop {
                position: 0
                color: "#d90b0c10"
            }
            GradientStop {
                position: 0.55
                color: "#330b0c10"
            }
            GradientStop {
                position: 1
                color: "#800b0c10"
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop {
                position: 0
                color: "#4d0b0c10"
            }
            GradientStop {
                position: 0.5
                color: "#260b0c10"
            }
            GradientStop {
                position: 1
                color: "#b30b0c10"
            }
        }
    }

    Glow {
        x: -300
        y: -340
        width: 840
        height: 580
        color: "#2960cdff"
    }

    Glow {
        x: parent.width * 0.48
        y: parent.height * 0.38
        width: 760
        height: 420
        color: "#244cc2ff"
    }
}
