pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import Halo.App
import Halo.Ui

// Five posters fanned on the halo ring, mirror-image about the centre one.
// Neighbours sit 112 px out from the centre poster, the outer pair 204 px,
// each pair at the same height so the arc dips symmetrically. A poster that
// fails to load keeps its dark card. Everything here is tilted, so nothing
// lands on the screen's pixels one to one: every picture and layer is
// filtered, which keeps the edges and corners smooth instead of stepped.
Item {
    id: root

    readonly property var posters: [
        { id: "tt11280740", rotation: -12, x: 452, y: 213, width: 172, height: 258, z: 1 },
        { id: "tt3581920", rotation: -6, x: 544, y: 171, width: 172, height: 258, z: 2, badge: "offline" },
        { id: "tt15398776", rotation: 0, x: 640, y: 137, width: 204, height: 306, z: 4, badge: "quality" },
        { id: "tt4574334", rotation: 6, x: 768, y: 171, width: 172, height: 258, z: 2 },
        { id: "tt1375666", rotation: 12, x: 860, y: 213, width: 172, height: 258, z: 1 }
    ]

    Rectangle {
        x: 412
        y: 220
        width: 660
        height: 200
        radius: 100
        rotation: -10
        color: "transparent"
        border.width: PixelAlign.pixels(2)
        PixelAlign.enabled: true
        border.color: "#8060cdff"
        layer.enabled: true
        layer.smooth: true
        layer.effect: MultiEffect {
            autoPaddingEnabled: true
            shadowEnabled: true
            shadowColor: "#524cc2ff"
            shadowBlur: 1
            blurMax: 50
        }
    }

    Repeater {
        model: root.posters

        Item {
            id: poster

            required property var modelData

            x: modelData.x
            y: modelData.y
            z: modelData.z
            width: modelData.width
            height: modelData.height
            rotation: modelData.rotation

            Rectangle {
                anchors.fill: parent
                radius: 12
                color: "#1a1c22"
                border.width: PixelAlign.pixels(1)
                PixelAlign.enabled: true
                border.color: "#1affffff"
                layer.enabled: true
                layer.smooth: true
                layer.effect: MultiEffect {
                    autoPaddingEnabled: true
                    shadowEnabled: true
                    shadowColor: "#99000000"
                    shadowBlur: 1
                    shadowVerticalOffset: 28
                    blurMax: 60
                }
            }

            ArtImage {
                anchors.fill: parent
                radius: 12
                scaled: true
                source: "https://images.metahub.space/poster/medium/" + poster.modelData.id + "/img"
            }

            Rectangle {
                anchors.fill: parent
                radius: 12
                gradient: Gradient {
                    GradientStop {
                        position: 0
                        color: "#24ffffff"
                    }
                    GradientStop {
                        position: 0.38
                        color: "#00ffffff"
                    }
                }
            }

            Rectangle {
                x: 10
                y: 10
                visible: poster.modelData.badge !== undefined
                width: chip.implicitWidth + 14
                height: chip.implicitHeight + 8
                radius: 4
                color: "#b3000000"

                AppText {
                    id: chip

                    anchors.centerIn: parent
                    text: poster.modelData.badge === "offline" ? "✓ OFFLINE" : "4K · HDR"
                    textFormat: Text.PlainText
                    color: poster.modelData.badge === "offline" ? "#7fdcff" : "#f4d27a"
                    font.family: HaloTheme.monoFamily
                    font.pixelSize: 11
                    font.bold: true
                    font.letterSpacing: 0.84
                }
            }
        }
    }
}
