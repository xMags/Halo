pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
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
    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width - 80, 560)
        height: errorColumn.height + 40
        radius: 10
        color: Qt.rgba(20 / 255, 20 / 255, 24 / 255, 0.86)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.14)
        visible: root.player.playbackError.length > 0
    }

    Column {
        id: errorColumn

        anchors.centerIn: parent
        width: Math.min(parent.width - 80, 560) - 48
        spacing: 4
        visible: root.player.playbackError.length > 0

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: 16
            font.weight: Font.DemiBold
            color: "#ffffff"
            text: qsTr("This source could not be played")
        }

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            font.pixelSize: 14
            color: Qt.rgba(1, 1, 1, 0.6)
            text: qsTr("%1. Go back and try another source.").arg(root.player.playbackError)
        }
    }

    Spinner {
        anchors.centerIn: parent
        visible: root.player.buffering
        size: 40
    }

    // The round and square buttons of the transport row (`.pround`, `.psquare`).
    component ChromeButton: T.AbstractButton {
        id: chromeButton

        property string iconName: ""
        property bool round: true

        width: 36
        height: 36
        focusPolicy: Qt.TabFocus

        background: Rectangle {
            radius: chromeButton.round ? 18 : 6
            color: chromeButton.hovered ? Qt.rgba(1, 1, 1, 0.18) : Qt.rgba(1, 1, 1, 0.1)

            FocusRing {
                controlRadius: parent.radius
                visible: chromeButton.visualFocus
            }
        }

        contentItem: Item {
            Icon {
                anchors.centerIn: parent
                set: "player"
                name: chromeButton.iconName
                size: 16
                color: "#ffffff"
            }
        }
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

        // The scrims: darkest at the edges the controls sit on.
        Rectangle {
            width: parent.width
            height: 160
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.rgba(0, 0, 0, 0.8) }
                GradientStop { position: 1; color: "transparent" }
            }
        }

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 240
            gradient: Gradient {
                GradientStop { position: 0; color: "transparent" }
                GradientStop { position: 1; color: Qt.rgba(4 / 255, 5 / 255, 8 / 255, 0.9) }
            }
        }

        Column {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: 26
            anchors.rightMargin: 26
            anchors.bottomMargin: 22

            // The seek bar: a 6 px track, what is read ahead, what is played,
            // and a white knob.
            Slider {
                id: bar

                x: 8
                width: parent.width - 16
                height: 32
                from: 0
                to: Math.max(1, root.player.duration)
                value: root.player.position
                live: false
                onMoved: root.player.seekAbsolute(value)

                background: Rectangle {
                    x: bar.leftPadding
                    y: bar.topPadding + bar.availableHeight / 2 - height / 2
                    width: bar.availableWidth
                    height: 6
                    radius: 3
                    color: Qt.rgba(1, 1, 1, 0.16)

                    Rectangle {
                        width: parent.width * Math.min(1, Math.max(0,
                            root.player.bufferedTo / Math.max(1, root.player.duration)))
                        height: parent.height
                        radius: 3
                        color: Qt.rgba(1, 1, 1, 0.24)
                    }

                    Rectangle {
                        width: bar.visualPosition * parent.width
                        height: parent.height
                        radius: 3
                        color: "#60cdff"
                    }
                }

                handle: Rectangle {
                    x: bar.leftPadding + bar.visualPosition * bar.availableWidth - width / 2
                    y: bar.topPadding + bar.availableHeight / 2 - height / 2
                    width: 16
                    height: 16
                    radius: 8
                    color: "#ffffff"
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
                    color: Qt.rgba(20 / 255, 20 / 255, 24 / 255, 0.86)
                    border.width: 1
                    border.color: Qt.rgba(1, 1, 1, 0.14)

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

            // Play, the ten-second steps, the time; at the right the tracks,
            // the speed, the volume, the fit and fullscreen.
            Item {
                width: parent.width
                height: 48

                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 10

                    T.AbstractButton {
                        id: playButton

                        anchors.verticalCenter: parent.verticalCenter
                        width: 44
                        height: 44
                        focusPolicy: Qt.TabFocus
                        Accessible.name: root.player.paused ? qsTr("Play") : qsTr("Pause")
                        onClicked: root.player.togglePause()

                        background: Rectangle {
                            radius: 22
                            color: "#ffffff"
                            opacity: playButton.hovered ? 0.9 : 1

                            FocusRing {
                                controlRadius: 22
                                visible: playButton.visualFocus
                            }
                        }

                        contentItem: Item {
                            Icon {
                                anchors.centerIn: parent
                                set: "player"
                                name: root.player.paused ? "play" : "pause"
                                size: 18
                                color: "#000000"
                            }
                        }
                    }

                    ChromeButton {
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "replay10"
                        Accessible.name: qsTr("Back 10 seconds")
                        onClicked: root.player.seekRelative(-10)
                    }

                    ChromeButton {
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "forward10"
                        Accessible.name: qsTr("Forward 10 seconds")
                        onClicked: root.player.seekRelative(10)
                    }

                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        leftPadding: 4
                        spacing: 7

                        Text {
                            text: root.formatTime(bar.pressed ? bar.value : root.player.position)
                            color: Qt.rgba(1, 1, 1, 0.82)
                            font.family: HaloTheme.monoFamily
                            font.pixelSize: 14
                            textFormat: Text.PlainText
                        }

                        Text {
                            text: "/"
                            color: Qt.rgba(1, 1, 1, 0.4)
                            font.family: HaloTheme.monoFamily
                            font.pixelSize: 14
                        }

                        Text {
                            text: root.formatTime(root.player.duration)
                            color: Qt.rgba(1, 1, 1, 0.4)
                            font.family: HaloTheme.monoFamily
                            font.pixelSize: 14
                            textFormat: Text.PlainText
                        }
                    }
                }

                Row {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8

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

                        ChromeButton {
                            iconName: "replay10"
                            Accessible.name: qsTr("Subtitles earlier")
                            onClicked: root.tracks.nudgeSubtitleDelay(-0.1)
                        }

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 52
                            horizontalAlignment: Text.AlignHCenter
                            text: (root.tracks.subtitleDelay > 0 ? "+" : "") + root.tracks.subtitleDelay.toFixed(1) + " s"
                            color: "#ffffff"
                            font.family: HaloTheme.monoFamily
                            font.pixelSize: 14
                            textFormat: Text.PlainText
                        }

                        ChromeButton {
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

                    // The volume: the glyph mutes, the slider sets it, the figure says it.
                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        leftPadding: 6

                        T.AbstractButton {
                            id: muteButton

                            anchors.verticalCenter: parent.verticalCenter
                            width: 28
                            height: 36
                            Accessible.name: root.player.muted ? qsTr("Unmute") : qsTr("Mute")
                            onClicked: root.player.muted = !root.player.muted

                            contentItem: Item {
                                Icon {
                                    anchors.centerIn: parent
                                    set: "player"
                                    name: root.player.muted || root.appVolume.volume === 0 ? "volumeOff" : "volume"
                                    size: 16
                                    color: Qt.rgba(1, 1, 1, 0.8)
                                }
                            }
                        }

                        Slider {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 96 + 20
                            leftPadding: 10
                            rightPadding: 10
                            from: 0
                            to: root.appVolume.maximum
                            value: root.player.muted ? 0 : root.appVolume.volume
                            onMoved: {
                                root.player.muted = false
                                root.appVolume.setVolume(Math.round(value))
                            }
                        }

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 34
                            text: (root.player.muted ? 0 : Math.round(root.appVolume.volume)) + "%"
                            color: "#ffffff"
                            font.family: HaloTheme.monoFamily
                            font.pixelSize: 14
                            textFormat: Text.PlainText
                        }
                    }

                    ChromeButton {
                        anchors.verticalCenter: parent.verticalCenter
                        round: false
                        iconName: root.player.fill ? "fitContain" : "fitFill"
                        Accessible.name: root.player.fill ? qsTr("Fit the whole picture") : qsTr("Crop to fill the window")
                        onClicked: root.player.fill = !root.player.fill
                    }

                    ChromeButton {
                        anchors.verticalCenter: parent.verticalCenter
                        round: false
                        iconName: root.windowFrame.fullscreen ? "exitFullscreen" : "enterFullscreen"
                        Accessible.name: qsTr("Fullscreen")
                        onClicked: root.windowFrame.toggleFullscreen()
                    }
                }
            }
        }
    }
}
