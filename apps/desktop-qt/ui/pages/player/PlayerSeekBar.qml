import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The seek bar: a 6 px track with what is read ahead and what is played, and
// a white knob. Dragging moves the knob and seeks once, on release, so a scrub
// across a remote stream asks for one seek, not dozens. While the pointer is
// over it a card above shows the picture and the time under the pointer.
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

    readonly property bool seekable: player.duration > 0
    readonly property real hoverFraction: hover.hovered
        ? Math.max(0, Math.min(1, (hover.point.position.x - leftPadding) / Math.max(1, availableWidth)))
        : 0
    readonly property real hoverSeconds: hoverFraction * Math.max(1, player.duration)
    /// The pointer is over the bar with its card up.
    readonly property bool previewing: hover.hovered && seekable

    from: 0
    to: Math.max(1, player.duration)
    value: player.position
    live: false
    enabled: seekable
    leftPadding: 8
    rightPadding: 8
    implicitHeight: 32
    focusPolicy: Qt.TabFocus
    Accessible.name: qsTr("Seek")
    onMoved: player.seekAbsolute(value)

    Keys.onLeftPressed: event => player.seekRelative(-(event.modifiers & Qt.ShiftModifier ? shortStep : step))
    Keys.onRightPressed: event => player.seekRelative(event.modifiers & Qt.ShiftModifier ? shortStep : step)

    background: Rectangle {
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

        FocusRing {
            anchors.margins: -6
            controlRadius: 3
            visible: control.visualFocus
        }
    }

    handle: Rectangle {
        x: control.leftPadding + (control.seekable ? control.visualPosition : 0) * control.availableWidth - width / 2
        y: control.topPadding + control.availableHeight / 2 - height / 2
        width: 16
        height: 16
        radius: 8
        color: "#ffffff"
    }

    HoverHandler {
        id: hover

        // Frames are asked for a few times a second, not on every pixel.
        onPointChanged: if (hovered) askTimer.restart()
    }

    Timer {
        id: askTimer

        interval: 90
        onTriggered: control.scrubPreview.requestAt(control.hoverSeconds)
    }

    // The card: 200 wide, a 112 tall picture, the time under it; kept over
    // the track's own span.
    Rectangle {
        id: card

        visible: control.previewing
        width: 200
        height: 4 + 112 + timeLabel.implicitHeight + 6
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

            x: 4
            y: 4
            width: parent.width - 8
            height: 112
            radius: 4
            color: "#060608"
            clip: true

            Image {
                anchors.fill: parent
                fillMode: Image.PreserveAspectFit
                cache: false
                asynchronous: true
                visible: control.scrubPreview.serial > 0
                source: control.scrubPreview.serial > 0
                    ? "image://scrubpreview/" + control.scrubPreview.serial : ""
            }

            // While a frame is on its way.
            Spinner {
                anchors.centerIn: parent
                visible: control.scrubPreview.serial === 0
                size: 22
            }
        }

        AppText {
            id: timeLabel

            anchors.horizontalCenter: parent.horizontalCenter
            y: picture.y + picture.height + 3
            text: control.formatTime(control.hoverSeconds)
            textFormat: Text.PlainText
            color: "#ffffff"
            font.family: HaloTheme.monoFamily
            font.pixelSize: 13
            font.features: { "tnum": 1 }
        }
    }
}
