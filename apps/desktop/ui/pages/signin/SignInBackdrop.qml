pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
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
                // Blurred at a sixth of the size: decoded at twice that, in
                // steps of 64 px, not at the picture's own size.
                sourceSize.width: Math.ceil(width / 3 / 64) * 64
                asynchronous: true
                opacity: status === Image.Ready && fader.shown === index ? 1 : 0
                // CSS blur(30px) is far past what MultiEffect reaches at full
                // size: blurred on a copy a sixth of the size.
                layer.enabled: true
                layer.smooth: true
                layer.textureSize: Qt.size(Math.max(1, Math.round(width / 6)), Math.max(1, Math.round(height / 6)))
                layer.effect: MultiEffect {
                    autoPaddingEnabled: false
                    blurEnabled: true
                    blur: 1
                    blurMax: 64
                    saturation: 0.25
                }

                Behavior on opacity {
                    NumberAnimation {
                        duration: 1800
                    }
                }
            }
        }

        // brightness(0.42): a multiply, which the effect's additive
        // brightness is not.
        Rectangle {
            anchors.fill: parent
            color: "black"
            opacity: 0.58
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
