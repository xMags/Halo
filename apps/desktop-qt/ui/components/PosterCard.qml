import QtQuick
import QtQuick.Window
import QtQuick.Effects
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The 2:3 poster card of every shelf and grid: art, a title line and a meta
// line under it that keeps its height even when empty, so cards line up.
// The width is the caller's; the height follows from it.
//
// Two looks. `Flat`: a hairline frame, a mono meta line, and the card
// lifting 2 px with a shadow under the pointer. `Raised`: the art always
// sits on a soft shadow with rounder corners and grows a little under the
// pointer, and the meta line is plain text.
T.AbstractButton {
    id: control

    enum Look {
        Flat,
        Raised
    }

    required property string title
    /// The mono line under the title, such as the year and rating.
    property string metaLine: ""
    property string poster: ""
    property string posterFallback: ""
    /// A chip in the art's top-left corner, such as `MOVIE`; empty for none.
    property string badge: ""
    /// "" for the striped placeholder, else "movie" or "series".
    property string placeholder: ""
    property int look: PosterCard.Look.Flat

    readonly property bool raised: look === PosterCard.Look.Raised
    /// The poster is in, or settled on the placeholder: what a shelf waits
    /// for before it shows its cards.
    readonly property bool artSettled: art.settled
    /// The poster fades in as it arrives (`ArtImage.fadeIn`).
    property bool artFadeIn: true
    readonly property real artRadius: raised ? 10 : 8

    /// A right click, or the menu key: where the menu belongs, in this
    /// card's coordinates.
    signal contextMenuRequested(real x, real y, bool keyboard)

    // Whole device pixels, as the width is (Shelf, FillGrid).
    readonly property real artHeight: Math.round(width * 1.5 * (Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1)) / (Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1)

    implicitWidth: 132
    implicitHeight: artHeight + 8 + 20 + 3 + 16
    hoverEnabled: true
    /// Drawn hovered: held back while a view around the card scrolls, so a
    /// wheel scroll does not light up every card it carries past the pointer.
    readonly property bool lit: ScrollHover.lit
    ScrollHover.inside: hovered

    Keys.onMenuPressed: contextMenuRequested(0, artHeight, true)

    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: eventPoint => control.contextMenuRequested(eventPoint.position.x,
                                                             eventPoint.position.y, false)
    }

    contentItem: Item {
        // A flat card lifts 2 px under the pointer.
        transform: Translate {
            y: control.lit && !control.raised ? -2 : 0

            Behavior on y {
                NumberAnimation {
                    duration: 120
                    easing.type: Easing.OutQuad
                }
            }
        }

        // The art and what frames it. A raised card grows from its centre
        // under the pointer; its strip leaves room around it for that.
        Item {
            id: figure

            width: parent.width
            height: control.artHeight
            scale: control.raised && control.lit ? 1.04 : 1

            Behavior on scale {
                NumberAnimation {
                    duration: 220
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: [0.2, 0.8, 0.2, 1, 1, 1]
                }
            }

            CardShadow {
                anchors.fill: parent
                visible: control.raised
            }

            // The hovered flat card's shadow, kept inside the card's sides so a
            // strip's clipped edges do not cut it.
            Rectangle {
                x: 6
                y: 8
                width: parent.width - 12
                height: control.artHeight - 8
                radius: 8
                visible: !control.raised
                color: HaloTheme.palette.cardHoverShadow
                opacity: control.lit ? 1 : 0
                layer.enabled: control.lit && !control.raised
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
                fadeIn: control.artFadeIn
                label: control.title
                placeholder: control.placeholder
                radius: control.artRadius
                // Filtered while the card grows under the pointer.
                scaled: figure.scale !== 1
            }

            // A raised card's shadow is its edge; a flat one has a hairline.
            Rectangle {
                anchors.fill: art
                visible: !control.raised
                radius: 8
                color: "transparent"
                border.width: PixelAlign.pixels(1)
                PixelAlign.enabled: true
                border.color: control.lit ? HaloTheme.palette.cardHoverStroke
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
        }

        Label {
            x: 1
            y: control.artHeight + 8
            width: parent.width - 2
            height: 20
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            text: control.title
            font.weight: control.raised ? Font.Medium : Font.Normal
        }

        MonoLabel {
            x: 1
            y: control.artHeight + 8 + 20 + 3
            width: parent.width - 2
            height: 16
            visible: !control.raised
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            text: control.metaLine
        }

        AppText {
            x: 1
            y: control.artHeight + 8 + 20 + 3
            width: parent.width - 2
            height: 16
            visible: control.raised
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            text: control.metaLine
            textFormat: Text.PlainText
            color: HaloTheme.palette.textTertiary
            font.family: HaloTheme.sansFamily
            font.pixelSize: 13
        }

        FocusRing {
            anchors.fill: figure
            controlRadius: control.artRadius
            visible: control.visualFocus
        }
    }
}
