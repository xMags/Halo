pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import Halo.App
import Halo.Ui

// Five posters fanned on the halo ring, mirror-image about the centre one.
// Neighbours sit 112 px out from the centre poster, the outer pair 204 px,
// each pair at the same height so the arc dips symmetrically. A poster that
// fails to load keeps its dark card.
//
// Everything here is tilted, so nothing lands on the screen's pixels one to
// one. What is seen is drawn directly, where the scene graph smooths edges
// at any angle: the posters as `tilted` art, the cards and the ring as plain
// rectangles. A layer's edge is cut hard once it is turned, so the shadows
// and the glow come from hidden copies just inside what covers them.
Item {
    id: root

    readonly property var posters: [
        { id: "tt11280740", rotation: -12, x: 452, y: 213, width: 172, height: 258, z: 1 },
        { id: "tt3581920", rotation: -6, x: 544, y: 171, width: 172, height: 258, z: 2, badge: "offline" },
        { id: "tt15398776", rotation: 0, x: 640, y: 137, width: 204, height: 306, z: 4, badge: "quality" },
        { id: "tt4574334", rotation: 6, x: 768, y: 171, width: 172, height: 258, z: 2 },
        { id: "tt1375666", rotation: 12, x: 860, y: 213, width: 172, height: 258, z: 1 }
    ]

    Item {
        x: 412
        y: 220
        width: 660
        height: 200
        rotation: -10

        // The glow's source: a thinner line down the middle of the ring.
        Rectangle {
            id: ringGlow

            anchors.fill: parent
            anchors.margins: 0.5
            radius: 99.5
            color: "transparent"
            border.width: 1
            border.color: "#8060cdff"
            visible: false
        }

        MultiEffect {
            anchors.fill: parent
            anchors.margins: 0.5
            source: ringGlow
            autoPaddingEnabled: true
            shadowEnabled: true
            shadowColor: "#524cc2ff"
            shadowBlur: 1
            blurMax: 50
        }

        Rectangle {
            anchors.fill: parent
            radius: 100
            color: "transparent"
            border.width: 2
            border.color: "#8060cdff"
            antialiasing: true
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

            // The shadow's source, a pixel inside the card that covers it.
            Rectangle {
                id: shadowShape

                anchors.fill: parent
                anchors.margins: 1
                radius: 11
                color: "#1a1c22"
                visible: false
            }

            MultiEffect {
                anchors.fill: parent
                anchors.margins: 1
                source: shadowShape
                autoPaddingEnabled: true
                shadowEnabled: true
                shadowColor: "#99000000"
                shadowBlur: 1
                shadowVerticalOffset: 28
                blurMax: 60
            }

            Rectangle {
                anchors.fill: parent
                radius: 12
                color: "#1a1c22"
                border.width: 1
                border.color: "#1affffff"
                antialiasing: true
            }

            ArtImage {
                anchors.fill: parent
                radius: 12
                tilted: true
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
                antialiasing: true

                AppText {
                    id: chip

                    anchors.centerIn: parent
                    text: poster.modelData.badge === "offline" ? "✓ OFFLINE" : "4K · HDR"
                    textFormat: Text.PlainText
                    // On a tilted poster, from its outlines: ClearType places
                    // each letter on whole pixels, which breaks a tilted line
                    // into steps.
                    renderType: poster.rotation !== 0 ? Text.CurveRendering : Text.NativeRendering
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
