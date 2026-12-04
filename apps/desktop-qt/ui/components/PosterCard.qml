import QtQuick
import QtQuick.Effects
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The 2:3 poster card of every shelf and grid: art, a title line and a mono
// line under it that keeps its height even when empty, so cards line up.
// The width is the caller's; the height follows from it.
T.AbstractButton {
    id: control

    required property string title
    /// The mono line under the title, such as the year and rating.
    property string metaLine: ""
    property string poster: ""
    property string posterFallback: ""
    /// A chip in the art's top-left corner, such as `MOVIE`; empty for none.
    property string badge: ""
    /// "" for the striped placeholder, else "movie" or "series".
    property string placeholder: ""

    /// A right click, or the menu key: where the menu belongs, in this
    /// card's coordinates.
    signal contextMenuRequested(real x, real y, bool keyboard)

    readonly property real artHeight: Math.round(width * 1.5)

    implicitWidth: 132
    implicitHeight: artHeight + 8 + 20 + 3 + 16
    hoverEnabled: true

    Keys.onMenuPressed: contextMenuRequested(0, artHeight, true)

    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: eventPoint => control.contextMenuRequested(eventPoint.position.x,
                                                             eventPoint.position.y, false)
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
            source: control.poster
            fallback: control.posterFallback
            label: control.title
            placeholder: control.placeholder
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

        Rectangle {
            x: 8
            y: 8
            visible: control.badge.length > 0
            width: badgeText.implicitWidth + 12
            height: badgeText.implicitHeight + 6
            radius: 3
            color: "#b0000000"

            AppText {
                id: badgeText

                anchors.centerIn: parent
                text: control.badge
                textFormat: Text.PlainText
                color: "#ffffff"
                font.family: HaloTheme.monoFamily
                font.pixelSize: 12
                font.bold: true
            }
        }

        Label {
            x: 1
            y: control.artHeight + 8
            width: parent.width - 2
            height: 20
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            text: control.title
        }

        MonoLabel {
            x: 1
            y: control.artHeight + 8 + 20 + 3
            width: parent.width - 2
            height: 16
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            text: control.metaLine
        }

        FocusRing {
            anchors.fill: art
            controlRadius: 8
            visible: control.visualFocus
        }
    }
}
