pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// The player's controls over the video, which shows through everything
// else: a seek bar, play and pause, ten-second steps, volume, speed, the
// audio and subtitle tracks and fullscreen. They show while the pointer
// moves, while paused and while scrubbing, and fade after a few seconds.
Item {
    id: root

    required property MpvPlayer player
    required property PlayerTracks tracks
    required property AppVolume appVolume
    required property ScrubPreview scrubPreview
    required property WindowPair windowFrame

    readonly property var speedValues: [0.5, 0.75, 1, 1.25, 1.5, 2]
    /// Keeps the controls shown (a check run's picture of them).
    property bool pinned: false
    readonly property bool controlsShown: pinned || player.paused || hideTimer.running || bar.pressed
                                          || menuOpen
    property bool menuOpen: false

    function formatTime(seconds) {
        const total = Math.max(0, Math.floor(seconds))
        const h = Math.floor(total / 3600)
        const m = Math.floor(total % 3600 / 60)
        const s = total % 60
        const pad = n => (n < 10 ? "0" : "") + n
        return (h > 0 ? h + ":" + pad(m) : m) + ":" + pad(s)
    }

    Timer {
        id: hideTimer

        interval: 2800
    }

    // Pointer: any movement reveals the controls, a click toggles playback,
    // a double click goes fullscreen.
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        onPositionChanged: hideTimer.restart()
        onClicked: root.player.togglePause()
        onDoubleClicked: root.windowFrame.toggleFullscreen()
        cursorShape: root.controlsShown ? Qt.ArrowCursor : Qt.BlankCursor
    }

    Shortcut { sequence: "Space"; enabled: root.visible; onActivated: root.player.togglePause() }
    Shortcut { sequence: "Left"; enabled: root.visible; onActivated: root.player.seekRelative(-10) }
    Shortcut { sequence: "Right"; enabled: root.visible; onActivated: root.player.seekRelative(10) }
    Shortcut { sequence: "Up"; enabled: root.visible; onActivated: root.appVolume.step(5) }
    Shortcut { sequence: "Down"; enabled: root.visible; onActivated: root.appVolume.step(-5) }
    Shortcut { sequence: "M"; enabled: root.visible; onActivated: root.player.muted = !root.player.muted }
    Shortcut { sequence: "F"; enabled: root.visible; onActivated: root.windowFrame.toggleFullscreen() }
    // Fill the window with the picture, cropping what does not fit.
    Shortcut { sequence: "Z"; enabled: root.visible; onActivated: root.player.fill = !root.player.fill }
    Shortcut {
        sequence: "Escape"
        enabled: root.visible && root.windowFrame.fullscreen
        onActivated: root.windowFrame.fullscreen = false
    }

    // The source could not be played: say so, and the way back is the arrow.
    Column {
        anchors.centerIn: parent
        width: Math.min(parent.width - 80, 480)
        spacing: 8
        visible: root.player.playbackError.length > 0

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: 20
            font.weight: Font.DemiBold
            color: "#ffffff"
            text: qsTr("This source could not be played")
        }

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            color: "#C8CCD6"
            text: qsTr("%1. Go back and try another source.").arg(root.player.playbackError)
        }
    }

    Spinner {
        anchors.centerIn: parent
        visible: root.player.buffering
        size: 40
    }

    Item {
        anchors.fill: parent
        opacity: root.controlsShown ? 1 : 0
        visible: opacity > 0

        Behavior on opacity {
            NumberAnimation {
                duration: 180
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 170
            gradient: Gradient {
                GradientStop {
                    position: 0
                    color: "#00000000"
                }
                GradientStop {
                    position: 1
                    color: "#cc000000"
                }
            }
        }

        Column {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 24
            spacing: 8

            // The seek bar, with the time at each end.
            Row {
                width: parent.width
                spacing: 12

                MonoLabel {
                    id: elapsed

                    anchors.verticalCenter: parent.verticalCenter
                    width: 56
                    horizontalAlignment: Text.AlignRight
                    text: root.formatTime(bar.pressed ? bar.value : root.player.position)
                    color: "#ffffff"
                }

                Slider {
                    id: bar

                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 56 * 2 - 24
                    from: 0
                    to: Math.max(1, root.player.duration)
                    value: root.player.position
                    live: false
                    onMoved: root.player.seekAbsolute(value)

                    // Under the played part, a fainter bar for what is already read ahead.
                    background: Rectangle {
                        x: bar.leftPadding
                        y: bar.topPadding + bar.availableHeight / 2 - height / 2
                        width: bar.availableWidth
                        height: 4
                        radius: 2
                        color: "#33FFFFFF"

                        Rectangle {
                            width: parent.width * Math.min(1, Math.max(0,
                                root.player.bufferedTo / Math.max(1, root.player.duration)))
                            height: parent.height
                            radius: 2
                            color: "#55FFFFFF"
                        }

                        Rectangle {
                            width: bar.visualPosition * parent.width
                            height: parent.height
                            radius: 2
                            color: HaloTheme.palette.accent
                        }
                    }

                    // The moment under the pointer, as a picture and a time.
                    readonly property real hoverFraction: hover.hovered
                        ? Math.max(0, Math.min(1, hover.point.position.x / Math.max(1, bar.width)))
                        : 0
                    readonly property real hoverSeconds: hoverFraction * Math.max(1, root.player.duration)

                    HoverHandler {
                        id: hover

                        // Frames are asked for a few times a second, not on every pixel.
                        onPointChanged: if (hovered) askTimer.restart()
                    }

                    Timer {
                        id: askTimer

                        interval: 90
                        onTriggered: root.scrubPreview.requestAt(bar.hoverSeconds)
                    }

                    Rectangle {
                        id: previewCard

                        readonly property real pictureWidth: 220

                        visible: hover.hovered && root.player.duration > 0
                        width: pictureWidth + 12
                        height: pictureWidth / root.scrubPreview.aspect + 12 + timeLabel.height
                        x: Math.max(-40, Math.min(bar.width - width + 40,
                                                  hover.point.position.x - width / 2))
                        y: -height - 14
                        radius: 8
                        color: "#E6101620"
                        border.width: 1
                        border.color: "#33FFFFFF"

                        Image {
                            x: 6
                            y: 6
                            width: previewCard.pictureWidth
                            height: previewCard.pictureWidth / root.scrubPreview.aspect
                            fillMode: Image.Stretch
                            cache: false
                            asynchronous: true
                            visible: root.scrubPreview.serial > 0
                            source: root.scrubPreview.serial > 0
                                ? "image://scrubpreview/" + root.scrubPreview.serial : ""
                        }

                        MonoLabel {
                            id: timeLabel

                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: 4
                            text: root.formatTime(bar.hoverSeconds)
                            color: "#ffffff"
                        }
                    }
                }

                MonoLabel {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 56
                    text: root.formatTime(root.player.duration)
                    color: "#ffffff"
                }
            }

            Item {
                width: parent.width
                height: 44

                Row {
                    spacing: 8
                    anchors.verticalCenter: parent.verticalCenter

                    IconButton {
                        controlSize: 40
                        iconSet: "player"
                        iconName: root.player.paused ? "play" : "pause"
                        Accessible.name: root.player.paused ? qsTr("Play") : qsTr("Pause")
                        onClicked: root.player.togglePause()
                    }

                    IconButton {
                        controlSize: 40
                        iconSet: "player"
                        iconName: "replay10"
                        Accessible.name: qsTr("Back 10 seconds")
                        onClicked: root.player.seekRelative(-10)
                    }

                    IconButton {
                        controlSize: 40
                        iconSet: "player"
                        iconName: "forward10"
                        Accessible.name: qsTr("Forward 10 seconds")
                        onClicked: root.player.seekRelative(10)
                    }

                    IconButton {
                        controlSize: 40
                        iconSet: "player"
                        iconName: root.player.muted || root.appVolume.volume === 0 ? "volumeOff" : "volume"
                        Accessible.name: qsTr("Mute")
                        onClicked: root.player.muted = !root.player.muted
                    }

                    Slider {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 110
                        from: 0
                        to: root.appVolume.maximum
                        value: root.player.muted ? 0 : root.appVolume.volume
                        onMoved: {
                            root.player.muted = false
                            root.appVolume.setVolume(Math.round(value))
                        }
                    }
                }

                Row {
                    spacing: 8
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter

                    ComboBox {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: root.tracks.audio.length > 1
                        labels: root.tracks.audio.map(t => t.label)
                        currentIndex: Math.max(0, root.tracks.audio.findIndex(t => t.selected))
                        onActivated: index => root.tracks.selectAudio(root.tracks.audio[index].id)
                    }

                    // Subtitles earlier or later, a tenth of a second at a time.
                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: root.tracks.subtitles.length > 1
                        spacing: 4

                        IconButton {
                            controlSize: 32
                            iconName: "back10"
                            Accessible.name: qsTr("Subtitles earlier")
                            onClicked: root.tracks.nudgeSubtitleDelay(-0.1)
                        }

                        MonoLabel {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 52
                            horizontalAlignment: Text.AlignHCenter
                            text: (root.tracks.subtitleDelay > 0 ? "+" : "") + root.tracks.subtitleDelay.toFixed(1) + " s"
                            color: "#ffffff"
                        }

                        IconButton {
                            controlSize: 32
                            iconName: "forward10"
                            Accessible.name: qsTr("Subtitles later")
                            onClicked: root.tracks.nudgeSubtitleDelay(0.1)
                        }
                    }

                    ComboBox {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: root.tracks.subtitles.length > 1
                        labels: root.tracks.subtitles.map(t => t.label)
                        currentIndex: Math.max(0, root.tracks.subtitles.findIndex(t => t.selected))
                        onActivated: index => root.tracks.selectSubtitle(root.tracks.subtitles[index].id)
                    }

                    ComboBox {
                        anchors.verticalCenter: parent.verticalCenter
                        labels: root.speedValues.map(v => v + "×")
                        currentIndex: Math.max(0, root.speedValues.indexOf(root.player.speed))
                        onActivated: index => root.player.speed = root.speedValues[index]
                    }

                    IconButton {
                        controlSize: 40
                        iconSet: "player"
                        iconName: root.windowFrame.fullscreen ? "exitFullscreen" : "enterFullscreen"
                        Accessible.name: qsTr("Fullscreen")
                        onClicked: root.windowFrame.toggleFullscreen()
                    }
                }
            }
        }
    }
}
