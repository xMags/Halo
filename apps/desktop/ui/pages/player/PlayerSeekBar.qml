pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The seek bar: a 6 px track with what is read ahead and what is played, and
// a white knob. Dragging moves the knob and seeks once, on release, so a scrub
// across a remote stream asks for one seek, not dozens. While the pointer is
// over it a card above shows the picture, the chapter's name and the time
// under the pointer. A file's chapters part the track with small gaps.
// Until the file reports a length the bar shows empty and does not seek.
T.Slider {
    id: control

    required property MpvPlayer player
    required property ScrubPreview scrubPreview
    /// Formats seconds as the player's clock.
    required property var formatTime
    /// Seconds an arrow key skips, and with Shift held.
    property int step: 10
    property int shortStep: 3
    /// The file's chapters, `{start, title}` (`PlayerChapters`); none: no marks.
    property PlayerChapters chapters: null

    readonly property bool seekable: player.duration > 0
    readonly property real hoverFraction: hover.hovered
        ? Math.max(0, Math.min(1, (hover.point.position.x - leftPadding) / Math.max(1, availableWidth)))
        : 0
    readonly property real hoverSeconds: hoverFraction * Math.max(1, player.duration)
    /// The pointer is over the bar with its card up.
    readonly property bool previewing: hover.hovered && seekable
    readonly property string hoverChapter: chapters && previewing ? chapters.titleAt(hoverSeconds) : ""

    from: 0
    to: Math.max(1, player.duration)
    live: false
    enabled: seekable
    leftPadding: 8
    rightPadding: 8
    implicitHeight: 32
    focusPolicy: Qt.TabFocus
    Accessible.name: qsTr("Seek")
    // With `live` off, a drag's `moved` comes before `value` follows the
    // knob, and none comes at a release where the last move left it. So the
    // pointer seeks once, when it lets go: Qt sets `value` to the drop point
    // while `pressed` still holds, which is kept here. The wheel sets
    // `value` first and seeks through `moved`.
    onMoved: {
        if (!pressed)
            player.seekAbsolute(value)
    }
    /// The drop point of the press under way; -1 while the knob has not moved.
    property real dropValue: -1
    onValueChanged: {
        if (pressed)
            dropValue = value
    }
    onPressedChanged: {
        if (pressed) {
            dropValue = -1
            return
        }
        if (seekable && dropValue >= 0)
            player.seekAbsolute(dropValue)
    }
    // Follows playback, or the point a seek is on its way to, except under
    // the pointer: a drag keeps its knob.
    Binding on value {
        when: !control.pressed
        value: control.player.intendedPosition
        restoreMode: Binding.RestoreNone
    }

    Keys.onLeftPressed: event => player.seekRelative(-(event.modifiers & Qt.ShiftModifier ? shortStep : step))
    Keys.onRightPressed: event => player.seekRelative(event.modifiers & Qt.ShiftModifier ? shortStep : step)

    background: Rectangle {
        id: track

        x: control.leftPadding
        y: control.topPadding + control.availableHeight / 2 - height / 2
        width: control.availableWidth
        height: 6
        radius: 3
        color: Qt.rgba(1, 1, 1, 0.16)

        Rectangle {
            width: control.seekable
                   ? parent.width * Math.min(1, Math.max(0, control.player.bufferedTo / control.player.duration))
                   : 0
            height: parent.height
            radius: 3
            color: Qt.rgba(1, 1, 1, 0.24)
        }

        Rectangle {
            width: control.seekable ? control.visualPosition * parent.width : 0
            height: parent.height
            radius: 3
            color: "#60cdff"
        }

        // A gap where each chapter after the first begins.
        Repeater {
            model: control.seekable && control.chapters ? control.chapters.chapters.slice(1) : []

            Rectangle {
                id: mark

                required property var modelData

                x: Math.round(track.width * Math.min(1, mark.modelData.start / control.player.duration)) - 1
                width: 3
                height: track.height
                color: "#000000"
                opacity: 0.85
            }
        }

        FocusRing {
            anchors.margins: -6
            controlRadius: 3
            visible: control.visualFocus
        }
    }

    // The slider maps the pointer over its width less the handle's: a handle
    // of no width makes that the whole track, the one the knob, the played
    // part and the hover card are drawn on, so a click lands on the time the
    // card showed. The knob is drawn around it.
    handle: Item {
        x: control.leftPadding + (control.seekable ? control.visualPosition : 0) * control.availableWidth
        y: control.topPadding + control.availableHeight / 2
        width: 0
        height: 0

        Rectangle {
            x: -width / 2
            y: -height / 2
            width: 16
            height: 16
            radius: 8
            color: "#ffffff"
        }
    }

    HoverHandler {
        id: hover
    }

    // A frame is asked for once the pointer rests, not on every pixel. This
    // follows the time the card shows: the handler's `pointChanged` comes
    // only as the pointer enters, so a frame asked on it stays the moment
    // the pointer came in at.
    onHoverSecondsChanged: if (previewing) askTimer.restart()

    Timer {
        id: askTimer

        property real askedSeconds: -1

        interval: 90
        onTriggered: {
            // Leaving the bar resets the time to zero: that asks for nothing.
            if (!control.previewing)
                return
            askedSeconds = control.hoverSeconds
            control.scrubPreview.requestAt(askedSeconds)
        }
    }

    // How far the pointer may drift from the moment a picture shows before
    // that picture counts as another moment: a few pixels of the track.
    readonly property real staleSeconds: 6 * Math.max(1, player.duration) / Math.max(1, availableWidth)

    // The card: a 256 by 144 picture filling its box, the time under it;
    // kept over the track's own span.
    Rectangle {
        id: card

        visible: control.previewing
        width: 4 + 256 + 4
        height: 4 + 144 + (chapterLabel.visible ? 3 + chapterLabel.implicitHeight : 0) + timeLabel.implicitHeight + 6
        x: Math.max(0, Math.min(control.width - width,
                                control.leftPadding + control.hoverFraction * control.availableWidth - width / 2))
        y: control.topPadding + control.availableHeight / 2 - 3 - 20 - height
        radius: 8
        color: Qt.rgba(16 / 255, 16 / 255, 20 / 255, 0.95)
        border.width: PixelAlign.grid.pixels(1)
        PixelAlign.enabled: true
        border.color: Qt.rgba(1, 1, 1, 0.14)

        Rectangle {
            id: picture

            // The picture shown is of the moment under the pointer.
            readonly property bool fresh: control.scrubPreview.serial > 0 && control.scrubPreview.current
                                          && Math.abs(control.scrubPreview.frameSeconds - control.hoverSeconds)
                                             <= control.staleSeconds
            // The frame for this moment failed: nothing is on its way, so the
            // box stays empty rather than loading for ever.
            readonly property bool failed: !control.scrubPreview.pending && !control.scrubPreview.current
                                           && !askTimer.running
                                           && Math.abs(askTimer.askedSeconds - control.hoverSeconds)
                                              <= control.staleSeconds
            readonly property bool loading: !fresh && !failed

            x: 4
            y: 4
            width: 256
            height: 144
            radius: 4
            color: "#060608"
            clip: true

            // Once the pointer leaves the moment a picture shows, the skeleton
            // takes its place at once: the card never shows another moment.
            // Light sweeps across it, as a pulse is lost on the dark video.
            Rectangle {
                anchors.fill: parent
                visible: picture.loading
                color: Qt.rgba(1, 1, 1, 0.08)

                Rectangle {
                    id: sweep

                    width: parent.width
                    height: parent.height
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, 0) }
                        GradientStop { position: 0.5; color: Qt.rgba(1, 1, 1, 0.22) }
                        GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, 0) }
                    }

                    NumberAnimation on x {
                        from: -sweep.width
                        to: sweep.width
                        duration: 1300
                        easing.type: Easing.InOutQuad
                        loops: Animation.Infinite
                        running: picture.loading && card.visible
                    }
                }
            }

            // The new frame fades in over the skeleton; it leaves at once.
            Image {
                id: frame

                anchors.fill: parent
                fillMode: Image.PreserveAspectCrop
                cache: false
                opacity: 0
                source: control.scrubPreview.serial > 0
                    ? "image://scrubpreview/" + control.scrubPreview.serial : ""

                NumberAnimation {
                    id: fadeIn

                    target: frame
                    property: "opacity"
                    to: 1
                    duration: 160
                    easing.type: Easing.OutCubic
                }
            }

            onFreshChanged: {
                fadeIn.stop()
                if (fresh)
                    fadeIn.start()
                else
                    frame.opacity = 0
            }
        }

        AppText {
            id: chapterLabel

            x: 8
            y: picture.y + picture.height + 4
            width: parent.width - 16
            visible: control.hoverChapter.length > 0
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: control.hoverChapter
            textFormat: Text.PlainText
            color: Qt.rgba(1, 1, 1, 0.72)
            font.family: HaloTheme.sansFamily
            font.pixelSize: 12
        }

        AppText {
            id: timeLabel

            anchors.horizontalCenter: parent.horizontalCenter
            y: chapterLabel.visible ? chapterLabel.y + chapterLabel.implicitHeight + 1
                                    : picture.y + picture.height + 3
            text: control.formatTime(control.hoverSeconds)
            textFormat: Text.PlainText
            color: "#ffffff"
            font.family: HaloTheme.monoFamily
            font.pixelSize: 13
            font.features: { "tnum": 1 }
        }
    }
}
