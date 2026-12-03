import QtQuick
import Halo.App

// The interface window: frameless and see-through, kept exactly over the
// window mpv paints. Whatever is not drawn here shows the video beneath.
Window {
    id: root

    required property MpvPlayer player
    required property WindowPair windowFrame

    // Shown and placed by the window pair, never by itself.
    visible: false
    color: "transparent"
    title: "Halo Preview"

    readonly property bool controlsShown: player.paused || hideTimer.running || seekArea.pressed
    readonly property bool titleBarShown: windowFrame.drawsTitleBar && !windowFrame.fullscreen
    readonly property int titleBarHeight: 32

    function formatTime(seconds) {
        const total = Math.max(0, Math.floor(seconds))
        const h = Math.floor(total / 3600)
        const m = Math.floor((total % 3600) / 60)
        const s = total % 60
        const pad = n => (n < 10 ? "0" : "") + n
        return (h > 0 ? h + ":" + pad(m) : m) + ":" + pad(s)
    }

    Timer {
        id: hideTimer
        interval: 2500
    }

    // Pointer: any movement reveals the controls, a click toggles playback.
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        onPositionChanged: hideTimer.restart()
        onClicked: root.player.togglePause()
    }

    Shortcut { sequence: "Space"; onActivated: root.player.togglePause() }
    Shortcut { sequence: "Left"; onActivated: root.player.seekRelative(-10) }
    Shortcut { sequence: "Right"; onActivated: root.player.seekRelative(10) }
    Shortcut { sequence: "F"; onActivated: root.windowFrame.toggleFullscreen() }
    Shortcut {
        sequence: "Escape"
        enabled: root.windowFrame.fullscreen
        onActivated: root.windowFrame.fullscreen = false
    }

    // Controls drawn over the video, which shows through everything else.
    Item {
        id: overlay
        anchors.fill: parent
        opacity: root.controlsShown ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 180 } }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 150
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#00000000" }
                GradientStop { position: 1.0; color: "#E6000000" }
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.topMargin: root.titleBarShown ? root.titleBarHeight : 0
            height: 90
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#B3000000" }
                GradientStop { position: 1.0; color: "#00000000" }
            }

            Text {
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.margins: 24
                color: "white"
                font.pixelSize: 20
                font.weight: Font.DemiBold
                text: "Halo"
            }

            Text {
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 24
                color: "#CCFFFFFF"
                font.pixelSize: 13
                text: root.player.hwdec.length > 0 ? "hwdec: " + root.player.hwdec : "software decode"
            }
        }

        Row {
            id: bar
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 24
            height: 40
            spacing: 16

            Rectangle {
                id: playButton
                width: 40
                height: 40
                radius: 20
                color: playArea.containsMouse ? "#40FFFFFF" : "#26FFFFFF"

                // Play triangle or pause bars, drawn rather than glyph-dependent.
                Canvas {
                    anchors.centerIn: parent
                    width: 16
                    height: 16
                    property bool paused: root.player.paused
                    onPausedChanged: requestPaint()
                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.reset()
                        ctx.fillStyle = "white"
                        if (paused) {
                            ctx.beginPath()
                            ctx.moveTo(3, 0)
                            ctx.lineTo(16, 8)
                            ctx.lineTo(3, 16)
                            ctx.closePath()
                            ctx.fill()
                        } else {
                            ctx.fillRect(1, 0, 5, 16)
                            ctx.fillRect(10, 0, 5, 16)
                        }
                    }
                }

                MouseArea {
                    id: playArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: root.player.togglePause()
                }
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: 56
                color: "white"
                font.pixelSize: 14
                font.family: "monospace"
                text: root.formatTime(seekArea.pressed ? seekArea.scrubSeconds : root.player.position)
            }

            Item {
                id: seekTrack
                anchors.verticalCenter: parent.verticalCenter
                width: bar.width - playButton.width - 56 - 56 - 16 * 3
                height: 28

                readonly property real fraction: root.player.duration > 0
                    ? Math.min(1, (seekArea.pressed ? seekArea.scrubSeconds : root.player.position) / root.player.duration)
                    : 0

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width
                    height: 4
                    radius: 2
                    color: "#40FFFFFF"

                    Rectangle {
                        width: parent.width * seekTrack.fraction
                        height: parent.height
                        radius: 2
                        color: "#5B8CFF"
                    }
                }

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    x: seekTrack.width * seekTrack.fraction - width / 2
                    width: 14
                    height: 14
                    radius: 7
                    color: "white"
                    visible: root.player.duration > 0
                }

                MouseArea {
                    id: seekArea
                    anchors.fill: parent
                    property real scrubSeconds: 0

                    function scrubTo(x) {
                        const f = Math.max(0, Math.min(1, x / width))
                        scrubSeconds = f * root.player.duration
                    }

                    onPressed: mouse => scrubTo(mouse.x)
                    onPositionChanged: mouse => scrubTo(mouse.x)
                    // Seeks once on release; scrubbing only moves the thumb.
                    onReleased: root.player.seekAbsolute(scrubSeconds)
                }
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: 56
                horizontalAlignment: Text.AlignRight
                color: "#CCFFFFFF"
                font.pixelSize: 14
                font.family: "monospace"
                text: root.formatTime(root.player.duration)
            }
        }
    }

    // Buffering indicator, shown regardless of the overlay.
    Text {
        anchors.centerIn: parent
        visible: root.player.buffering
        color: "white"
        font.pixelSize: 22
        text: "Buffering…"
    }

    // App-drawn title bar, where the platform leaves that to the app. Opaque:
    // the picture is kept clear of it by mpv's top margin.
    Rectangle {
        id: titleBar
        visible: root.titleBarShown
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: root.titleBarHeight
        color: "#0a0c11"

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton
            onPressed: root.windowFrame.startMove()
            onDoubleClicked: root.windowFrame.toggleMaximized()
        }

        // The host's own top resize border lies under this window.
        MouseArea {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 4
            visible: !root.windowFrame.maximized
            cursorShape: Qt.SizeVerCursor
            onPressed: root.windowFrame.startResize(Qt.TopEdge)
        }

        Text {
            anchors.left: parent.left
            anchors.leftMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            color: "#c7cdd9"
            font.pixelSize: 12
            text: root.title
        }

        Row {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom

            component CaptionButton: Rectangle {
                id: captionButton
                property string glyph
                property color hoverColor: "#26ffffff"
                signal clicked()

                width: 46
                height: parent.height
                color: captionArea.containsMouse ? hoverColor : "transparent"

                Text {
                    anchors.centerIn: parent
                    color: "#f4f6fb"
                    font.pixelSize: 13
                    text: captionButton.glyph
                }

                MouseArea {
                    id: captionArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: captionButton.clicked()
                }
            }

            CaptionButton {
                glyph: "–"
                onClicked: root.windowFrame.minimize()
            }
            CaptionButton {
                glyph: root.windowFrame.maximized ? "❐" : "□"
                onClicked: root.windowFrame.toggleMaximized()
            }
            CaptionButton {
                glyph: "✕"
                hoverColor: "#c42b1c"
                onClicked: root.windowFrame.requestClose()
            }
        }
    }
}
