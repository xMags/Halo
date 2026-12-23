import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A continue-watching card: the episode's still (else the title's backdrop,
// else its poster) in a 16:9 frame on a soft shadow, the title's logo at its
// foot on the left and the time left on the right, over a dark fade, the
// episode in the top left corner, and the progress as a thin line along the
// edge. Under it, the title's name. It grows a little under the pointer, as
// Home's poster cards do.
T.AbstractButton {
    id: control

    required property var item
    property real cardWidth: 300

    /// The picture is in, or settled on the placeholder: what the shelf
    /// waits for before it shows its cards.
    readonly property bool artSettled: art.settled && (logoSource.length === 0 || titleLogo.settled)
    /// The title's logo, laid over the picture; empty for none.
    readonly property string logoSource: item.logo || ""
    /// The progress strip is drawn by `shaders/card_progress.frag` where
    /// shaders are built (`Artwork.exact`).
    readonly property bool exactStrip: Artwork.exact
    /// The still fades in as it arrives (`ArtImage.fadeIn`).
    property bool artFadeIn: true

    /// A right click, or the menu key: where the menu belongs, in this card.
    signal contextMenuRequested(real x, real y, bool keyboard)

    // Whole device pixels, as the width is (Shelf).
    readonly property real artHeight: Math.round(cardWidth * 9 / 16 * PixelAlign.grid.ratio) / PixelAlign.grid.ratio
    readonly property real progress: item.promoted || item.durationSec <= 0
                                     ? 0 : Math.min(1, item.positionSec / item.durationSec)

    implicitWidth: cardWidth
    implicitHeight: artHeight + 8 + 20 + 3 + 16
    hoverEnabled: true
    /// Drawn hovered: held back while a view around the card scrolls
    /// (ScrollHover).
    readonly property bool lit: ScrollHover.lit
    ScrollHover.inside: hovered
    Accessible.name: item.name

    Keys.onMenuPressed: control.contextMenuRequested(control.width / 2, control.artHeight / 2, true)

    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: eventPoint => control.contextMenuRequested(eventPoint.position.x,
                                                             eventPoint.position.y, false)
    }

    /// `S2 E4` for an episode; nothing for a film.
    readonly property string episode: {
        const label = Format.episodeLabel(item.tag || "")
        return label !== (item.tag || "") ? label : ""
    }
    /// `18 min left`, `1 h 4 min left`, or `Up next` for the next episode.
    readonly property string timeLeft: {
        if (item.promoted)
            return qsTr("Up next")
        const seconds = item.durationSec - item.positionSec
        if (!(seconds > 0))
            return ""
        const minutes = Math.max(1, Math.round(seconds / 60))
        const hours = Math.floor(minutes / 60)
        return hours > 0 ? qsTr("%1 h %2 min left").arg(hours).arg(minutes % 60)
                         : qsTr("%1 min left").arg(minutes)
    }

    contentItem: Item {
        Item {
            id: figure

            width: parent.width
            height: control.artHeight
            scale: control.lit ? 1.04 : 1

            Behavior on scale {
                NumberAnimation {
                    duration: 220
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: [0.2, 0.8, 0.2, 1, 1, 1]
                }
            }

            CardShadow {
                anchors.fill: parent
            }

            ArtImage {
                id: art

                width: parent.width
                height: control.artHeight
                radius: 10
                // Filtered while the card grows under the pointer.
                scaled: figure.scale !== 1
                // Nothing is shown until the episode's still is known, so the
                // card never shows the poster first and then swaps it.
                waiting: control.item.stillKnown === false
                fadeIn: control.artFadeIn
                source: control.item.still || ""
                fallback: control.item.poster || ""
                placeholder: control.item.type === "series" ? "series" : "movie"
            }

            // Darkens the foot so the logo and the time read on any picture,
            // in either theme.
            Rectangle {
                anchors.fill: parent
                radius: 10
                visible: art.loaded
                gradient: Gradient {
                    GradientStop {
                        position: 0.4
                        color: "transparent"
                    }
                    GradientStop {
                        position: 1
                        color: Qt.rgba(0, 0, 0, 0.66)
                    }
                }
            }

            // Darkens the top behind the episode, as the foot is darkened.
            Rectangle {
                anchors.fill: parent
                radius: 10
                visible: art.loaded && episodeText.visible
                gradient: Gradient {
                    GradientStop {
                        position: 0
                        color: Qt.rgba(0, 0, 0, 0.5)
                    }
                    GradientStop {
                        position: 0.35
                        color: "transparent"
                    }
                }
            }

            AppText {
                id: episodeText

                x: 14
                y: 12
                width: parent.width - 28
                elide: Text.ElideRight
                visible: text.length > 0
                text: control.episode
                textFormat: Text.PlainText
                color: art.loaded ? "#ffffff" : HaloTheme.palette.textPrimary
                font.family: HaloTheme.sansFamily
                font.pixelSize: 13
                font.weight: Font.DemiBold
                font.features: { "tnum": 1 }
                style: Text.Raised
                styleColor: art.loaded ? Qt.rgba(0, 0, 0, 0.45) : "transparent"
            }

            TitleLogo {
                id: titleLogo

                x: 14
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 18
                visible: drawn
                source: control.logoSource
                treatment: "original"
                ink: "#ffffff"
                // The picture's dark fade, or the placeholder of the dark theme.
                darkGround: art.loaded || HaloTheme.dark
                maxWidth: Math.min(control.width * 0.5, control.width - timeText.implicitWidth - 44)
                maxHeight: control.artHeight * 0.26
                shadow: true
                scaled: figure.scale !== 1
            }

            AppText {
                id: timeText

                anchors.right: parent.right
                anchors.rightMargin: 14
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 18
                visible: text.length > 0
                text: control.timeLeft
                textFormat: Text.PlainText
                // White over the picture's dark fade; without a picture there
                // is no fade, and the placeholder takes the theme's own text.
                color: art.loaded ? "#ffffff" : HaloTheme.palette.textPrimary
                font.family: HaloTheme.sansFamily
                font.pixelSize: 13
                font.weight: Font.DemiBold
                font.features: { "tnum": 1 }
                style: Text.Raised
                styleColor: art.loaded ? Qt.rgba(0, 0, 0, 0.45) : "transparent"
            }

            // The progress, as Halo Desktop draws it: a 3 px strip along the
            // picture's foot, the watched share in the accent over a dark
            // track, cut by the card's own corners.
            ShaderEffect {
                anchors.fill: parent
                visible: control.progress > 0 && control.exactStrip
                PixelAlign.enabled: true

                property size frame: Qt.size(width, height)
                property real radius: 10
                property real pixelRatio: PixelAlign.grid.ratio
                property real strip: 3
                property real progress: control.progress
                property color fill: HaloTheme.palette.accent
                property color track: Qt.rgba(0, 0, 0, 0.45)

                fragmentShader: "qrc:/qt/qml/Halo/Ui/shaders/card_progress.frag.qsb"
            }

            // Without the shader: the strip inside the corners' curve.
            Rectangle {
                x: 10
                y: parent.height - 3
                width: parent.width - 20
                height: 3
                visible: control.progress > 0 && !control.exactStrip
                color: Qt.rgba(0, 0, 0, 0.45)

                Rectangle {
                    width: parent.width * control.progress
                    height: parent.height
                    color: HaloTheme.palette.accent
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
            text: control.item.name
            font.pixelSize: 15
            font.weight: Font.DemiBold
        }

        FocusRing {
            anchors.fill: figure
            controlRadius: 10
            visible: control.visualFocus
        }
    }
}
