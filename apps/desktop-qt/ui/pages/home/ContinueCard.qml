import QtQuick
import QtQuick.Effects
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A continue-watching card (`.cw-card`, shelves.css): the episode's still
// (else the title's backdrop, else its poster) in a 16:9 frame with the tag
// at the top left, the time left at the bottom right and the progress along
// the bottom, then the name and the tag beneath. It lifts under the pointer,
// as a poster card does.
T.AbstractButton {
    id: control

    required property var item
    property real cardWidth: 300

    /// A right click, or the menu key: where the menu belongs, in this card.
    signal contextMenuRequested(real x, real y, bool keyboard)

    readonly property real artHeight: Math.round(cardWidth * 9 / 16)
    readonly property real progress: item.promoted || item.durationSec <= 0
                                     ? 0 : Math.min(1, item.positionSec / item.durationSec)

    implicitWidth: cardWidth
    implicitHeight: artHeight + 8 + 20 + 3 + 16
    hoverEnabled: true
    Accessible.name: item.name

    Keys.onMenuPressed: control.contextMenuRequested(control.width / 2, control.artHeight / 2, true)

    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: eventPoint => control.contextMenuRequested(eventPoint.position.x,
                                                             eventPoint.position.y, false)
    }

    // A chip on the art: mono capitals on a dark plate.
    component Chip: Rectangle {
        property alias text: chipText.text

        width: chipText.implicitWidth + 12
        height: chipText.implicitHeight + 6
        radius: 3
        color: "#b0000000"

        AppText {
            id: chipText

            anchors.centerIn: parent
            textFormat: Text.PlainText
            color: "#ffffff"
            font.family: HaloTheme.monoFamily
            font.pixelSize: 12
            font.bold: true
        }
    }

    contentItem: Item {
        // The whole card lifts 2 px under the pointer.
        transform: Translate {
            y: control.hovered ? -2 : 0

            Behavior on y {
                NumberAnimation {
                    duration: 120
                    easing.type: Easing.OutQuad
                }
            }
        }

        // The hovered card's shadow, kept inside the card's sides so a
        // strip's clipped edges do not cut it.
        Rectangle {
            x: 6
            y: 8
            width: parent.width - 12
            height: control.artHeight - 8
            radius: 8
            color: HaloTheme.palette.cardHoverShadow
            opacity: control.hovered ? 1 : 0
            layer.enabled: control.hovered
            layer.effect: MultiEffect {
                autoPaddingEnabled: true
                blurEnabled: true
                blur: 1
                blurMax: 16
            }

            Behavior on opacity {
                NumberAnimation {
                    duration: 120
                }
            }
        }

        ArtImage {
            id: art

            width: parent.width
            height: control.artHeight
            source: control.item.still || ""
            fallback: control.item.poster || ""
            label: qsTr("EPISODE STILL")

            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 3
                color: Qt.rgba(0, 0, 0, 0.451)

                Rectangle {
                    width: parent.width * control.progress
                    height: parent.height
                    color: HaloTheme.palette.accent
                }
            }
        }

        Rectangle {
            anchors.fill: art
            radius: 8
            color: "transparent"
            border.width: PixelAlign.pixels(1)
            PixelAlign.enabled: true
            border.color: control.hovered ? HaloTheme.palette.cardHoverStroke
                                          : HaloTheme.palette.cardStroke

            Behavior on border.color {
                ColorAnimation {
                    duration: 120
                }
            }
        }

        Chip {
            x: 8
            y: 8
            text: control.item.tag || ""
        }

        Chip {
            x: art.width - width - 8
            y: control.artHeight - height - 8
            text: control.item.left || ""
        }

        Label {
            x: 1
            y: control.artHeight + 8
            width: parent.width - 2
            height: 20
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            text: control.item.name
        }

        MonoLabel {
            x: 1
            y: control.artHeight + 8 + 20 + 3
            width: parent.width - 2
            height: 16
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            text: control.item.tag || ""
        }

        FocusRing {
            anchors.fill: art
            controlRadius: 8
            visible: control.visualFocus
        }
    }
}
