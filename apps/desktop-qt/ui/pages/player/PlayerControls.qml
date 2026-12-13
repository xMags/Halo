pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The player's controls over the video, which shows through everything else
// (`player.css`). At the top the way back and what is playing, with the
// picture's quality medal at the right; at the bottom the chips that open the
// Playback panel (subtitles, audio, speed) beside the key hints, the seek
// bar, and the transport row. They show while the pointer moves or rests on
// them, while paused, while scrubbing and while the panel is open, and fade
// after three seconds. A click on the video pauses (after a beat, so a double click can
// mean fullscreen instead), or closes the panel when it is open.
Item {
    id: root

    required property MpvPlayer player
    required property PlayerTracks tracks
    required property AppVolume appVolume
    required property ScrubPreview scrubPreview
    required property AppWindow windowFrame
    required property SettingsModel settings
    required property NextEpisode nextEpisode
    /// Room the window's own title bar takes at the top (0 in fullscreen).
    property real topInset: 0
    /// The video item, which the controls' glass frosts and takes the colour
    /// of; none where it cannot be copied (the HDR compositor draws it).
    property Item video: null
    /// The show, or the film's title.
    property string heading: ""
    /// `S1 E2` for an episode.
    property string episodeTag: ""
    /// The episode's own name.
    property string episodeName: ""
    /// Keeps the controls shown (a check run's picture of them).
    property bool pinned: false
    /// There is a sources sheet to go back to (not with `--player`).
    property bool canGoBack: true
    /// The open part of the Playback panel: `audio`, `subtitles`, `speed`, or empty.
    property string panelTab: ""
    readonly property bool panelOpen: panelTab.length > 0
    /// Which half of the subtitles tab the panel opens on: `tracks` or `appearance`.
    property string panelSubtitleTab: "tracks"
    /// What went wrong with a choice in the panel, until dismissed.
    property string notice: ""
    /// The Up next card was opened from its chip.
    property bool upNextOpen: false
    /// The Up next card shows: opened from its chip, or counting down at the end.
    readonly property bool upNextShown: nextEpisode.available && (upNextOpen || nextEpisode.counting)

    /// Asks to leave the player for the sources.
    signal backRequested()

    // A pointer resting on the controls, or dragging the volume, keeps them:
    // only the picture's own area times out.
    readonly property bool controlsShown: pinned || player.paused || hideTimer.running || seekBar.pressed
                                          || seekBar.previewing || panelOpen
                                          || topBarHover.hovered || bottomBarHover.hovered
                                          || volumeSlider.pressed
    readonly property string speedLabel: {
        const speed = player.speed
        return (speed % 1 === 0 ? speed.toString() : speed.toFixed(2).replace(/0$/, "")) + "×"
    }
    readonly property var quality: PlayerPolicy.videoQuality(player.videoWidth, player.videoHeight,
                                                             player.videoGamma, player.dolbyVision)

    function formatTime(seconds) {
        const total = Math.max(0, Math.floor(seconds))
        const h = Math.floor(total / 3600)
        const m = Math.floor(total % 3600 / 60)
        const s = total % 60
        const pad = n => (n < 10 ? "0" : "") + n
        return (h > 0 ? h + ":" + pad(m) : m) + ":" + pad(s)
    }

    /// Opens `tab` of the panel, or closes the panel when `tab` is open.
    function togglePanel(tab) {
        panelTab = panelTab === tab ? "" : tab
    }

    function poke() {
        hideTimer.restart()
    }

    Timer {
        id: hideTimer

        interval: 3000
    }

    Connections {
        target: root.tracks

        function onNotice(text: string) {
            root.notice = text
        }
    }

    Connections {
        target: root.nextEpisode

        function onChanged() {
            // A new episode starts with the card put away; the end closes the
            // panel so the countdown is seen.
            if (!root.nextEpisode.available)
                root.upNextOpen = false
            if (root.nextEpisode.counting)
                root.panelTab = ""
        }
    }

    // A click waits this long for a second one, so a double click goes
    // fullscreen without pausing on the way.
    Timer {
        id: clickTimer

        interval: 220
        onTriggered: root.player.togglePause()
    }

    // Pointer: any movement reveals the controls; see the top of this file.
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: root.controlsShown ? Qt.ArrowCursor : Qt.BlankCursor
        onPositionChanged: root.poke()
        onClicked: {
            if (root.panelOpen) {
                root.panelTab = ""
                return
            }
            clickTimer.restart()
        }
        onDoubleClicked: {
            clickTimer.stop()
            root.windowFrame.toggleFullscreen()
        }
    }

    Shortcut { sequence: "Space"; enabled: root.visible; onActivated: { root.poke(); root.player.togglePause() } }
    // The arrows skip the step chosen in Settings; with Shift, a short skip
    // to find a moment.
    readonly property int shortSkip: 3
    Shortcut { sequence: "Left"; enabled: root.visible; onActivated: { root.poke(); root.player.seekRelative(-root.settings.seekStep) } }
    Shortcut { sequence: "Right"; enabled: root.visible; onActivated: { root.poke(); root.player.seekRelative(root.settings.seekStep) } }
    Shortcut { sequence: "Shift+Left"; enabled: root.visible; onActivated: { root.poke(); root.player.seekRelative(-root.shortSkip) } }
    Shortcut { sequence: "Shift+Right"; enabled: root.visible; onActivated: { root.poke(); root.player.seekRelative(root.shortSkip) } }
    // The mixer's level is followed only while the player is on screen.
    Binding {
        target: root.appVolume
        property: "following"
        value: root.visible
    }

    Shortcut { sequence: "Up"; enabled: root.visible; onActivated: { root.poke(); root.appVolume.step(5) } }
    Shortcut { sequence: "Down"; enabled: root.visible; onActivated: { root.poke(); root.appVolume.step(-5) } }
    Shortcut { sequence: "M"; enabled: root.visible; onActivated: root.player.muted = !root.player.muted }
    Shortcut { sequence: "F"; enabled: root.visible; onActivated: root.windowFrame.toggleFullscreen() }
    // Fill the window with the picture, cropping what does not fit.
    Shortcut { sequence: "Z"; enabled: root.visible; onActivated: root.player.fill = !root.player.fill }
    // Escape peels one layer: a row opened in the panel first, then the
    // panel, then fullscreen.
    Shortcut {
        sequence: "Escape"
        enabled: root.visible && (root.panelOpen || root.windowFrame.fullscreen)
        onActivated: {
            const panel = panelLoader.item as PlaybackPanel
            if (panel && panel.expandedRow.length > 0)
                panel.expandedRow = ""
            else if (root.panelOpen)
                root.panelTab = ""
            else
                root.windowFrame.fullscreen = false
        }
    }

    // ── Over the picture, whether or not the controls show ────────────────

    // The source could not be played: say so, and offer the sources again.
    PlayerAlertCard {
        anchors.centerIn: parent
        visible: root.player.playbackError.length > 0
        title: qsTr("Playback stopped")
        text: root.player.playbackError
        canChooseAnother: root.canGoBack
        onChooseAnotherRequested: root.backRequested()
    }

    // A choice in the panel that could not be carried out.
    Item {
        anchors.centerIn: parent
        visible: root.notice.length > 0
        width: noticeRow.implicitWidth + 40
        height: noticeRow.implicitHeight + 24

        Glass {
            anchors.fill: parent
            radius: 8
            backdrop: root.video
            shadow: false
            blurRadius: 24
            ground: "black"
            fill: Qt.rgba(20 / 255, 20 / 255, 24 / 255, 0.55)
            edge: Qt.rgba(1, 1, 1, 0.14)
            shine: Qt.rgba(1, 1, 1, 0.06)
            tinted: true
        }

        Row {
            id: noticeRow

            anchors.centerIn: parent
            spacing: 10

            AppText {
                anchors.verticalCenter: parent.verticalCenter
                text: root.notice
                textFormat: Text.PlainText
                color: "#ffffff"
                font.family: HaloTheme.sansFamily
                font.pixelSize: 15
            }

            Button {
                anchors.verticalCenter: parent.verticalCenter
                controlHeight: 30
                text: qsTr("Dismiss")
                onClicked: root.notice = ""
            }
        }
    }

    // The loading ring: at once while a file opens (larger, captioned, the
    // screen still black), after a beat for a stall mid-playback, and up long
    // enough not to blink.
    Item {
        id: loading

        readonly property bool stalled: (!root.player.firstFrameReady || root.player.buffering || root.player.seekPending)
                                        && !root.player.paused && !seekBar.pressed
                                        && root.player.playbackError.length === 0
        property bool shown: false
        property double shownAt: 0

        anchors.centerIn: parent
        width: ring.width
        height: ring.height + (caption.visible ? 16 + caption.implicitHeight : 0)
        visible: shown

        onStalledChanged: update()
        Component.onCompleted: update()

        function update() {
            if (stalled) {
                holdTimer.stop()
                if (!root.player.firstFrameReady) {
                    show()
                    return
                }
                showTimer.restart()
                return
            }
            showTimer.stop()
            const hold = Math.max(0, 500 - (Date.now() - shownAt))
            if (!shown || hold === 0) {
                shown = false
                return
            }
            holdTimer.interval = hold
            holdTimer.restart()
        }

        function show() {
            if (!shown)
                shownAt = Date.now()
            shown = true
        }

        Timer {
            id: showTimer

            interval: 350
            onTriggered: loading.show()
        }

        Timer {
            id: holdTimer

            onTriggered: loading.shown = false
        }

        Spinner {
            id: ring

            anchors.horizontalCenter: parent.horizontalCenter
            size: root.player.firstFrameReady ? (root.windowFrame.fullscreen ? 44 : 36)
                                              : (root.windowFrame.fullscreen ? 72 : 56)
        }

        AppText {
            id: caption

            anchors.horizontalCenter: parent.horizontalCenter
            y: ring.height + 16
            visible: !root.player.firstFrameReady
            text: qsTr("LOADING VIDEO")
            textFormat: Text.PlainText
            color: Qt.rgba(1, 1, 1, 0.72)
            font.family: HaloTheme.monoFamily
            font.pixelSize: 12
            font.weight: Font.Bold
            font.letterSpacing: 1.92
        }
    }

    Item {
        anchors.centerIn: parent
        visible: root.player.paused && root.player.playbackError.length === 0 && !loading.shown
        width: pausedLabel.implicitWidth + 52
        height: pausedLabel.implicitHeight + 28

        Glass {
            anchors.fill: parent
            radius: 8
            backdrop: root.video
            shadow: false
            blurRadius: 24
            ground: "black"
            fill: Qt.rgba(20 / 255, 20 / 255, 24 / 255, 0.5)
            edge: Qt.rgba(1, 1, 1, 0.14)
            shine: Qt.rgba(1, 1, 1, 0.06)
            tinted: true
        }

        AppText {
            id: pausedLabel

            anchors.centerIn: parent
            text: qsTr("Paused")
            textFormat: Text.PlainText
            color: "#ffffff"
            font.family: HaloTheme.sansFamily
            font.pixelSize: 16
            font.weight: Font.DemiBold
        }
    }

    // The decoded picture's medal: about the whole file, so it does not fade
    // with the controls. The panel's close button takes its corner.
    QualityMedal {
        anchors.right: parent.right
        anchors.rightMargin: 24
        y: root.topInset + 18 + (34 - height) / 2
        visible: root.quality.plate !== undefined && !root.panelOpen
        plate: root.quality.plate || ""
        tag: root.quality.tag || ""
        finish: root.quality.finish || "plain"
        size: root.windowFrame.fullscreen ? QualityMedal.Size.Large : QualityMedal.Size.Medium
    }

    // ── The controls, which fade ──────────────────────────────────────────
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
            height: root.topInset + 160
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

        PlayerTopBar {
            x: 24
            y: root.topInset + 18
            width: parent.width - 48 - 140
            heading: root.heading
            episodeTag: root.episodeTag
            episodeName: root.episodeName
            canGoBack: root.canGoBack
            onBackRequested: root.backRequested()

            HoverHandler {
                id: topBarHover
            }
        }

        Column {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: 26
            anchors.rightMargin: 26
            anchors.bottomMargin: 22

            HoverHandler {
                id: bottomBarHover
            }

            // The chips that open the panel, and the keys at the right.
            Item {
                width: parent.width
                height: chips.height

                Row {
                    id: chips

                    spacing: 10

                    PlayerChip {
                        backdrop: root.video
                        kicker: qsTr("SUBTITLES")
                        value: root.tracks.activeSubtitleLabel.length > 0 ? root.tracks.activeSubtitleLabel : qsTr("Off")
                        on: root.panelTab === "subtitles"
                        onClicked: root.togglePanel("subtitles")
                    }

                    PlayerChip {
                        backdrop: root.video
                        kicker: qsTr("AUDIO")
                        value: root.tracks.activeAudioLabel.length > 0 ? root.tracks.activeAudioLabel : qsTr("Default")
                        on: root.panelTab === "audio"
                        onClicked: root.togglePanel("audio")
                    }

                    PlayerChip {
                        backdrop: root.video
                        kicker: qsTr("SPEED")
                        value: root.speedLabel
                        on: root.panelTab === "speed"
                        onClicked: root.togglePanel("speed")
                    }

                    PlayerChip {
                        backdrop: root.video
                        visible: root.nextEpisode.available
                        kicker: qsTr("UP NEXT")
                        value: root.nextEpisode.tag.length > 0
                               ? (root.nextEpisode.tag + " " + root.nextEpisode.title).trim()
                               : qsTr("Next episode")
                        on: root.upNextShown
                        onClicked: root.upNextOpen = !root.upNextOpen
                    }
                }

                AppText {
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 8
                    visible: parent.width - chips.width > implicitWidth + 24
                    text: qsTr("SPACE PLAY · ←/→ 10 S · F FULL SCREEN · Z FILL · ESC EXIT")
                    textFormat: Text.PlainText
                    color: Qt.rgba(1, 1, 1, 0.44)
                    font.family: HaloTheme.monoFamily
                    font.pixelSize: 12
                }
            }

            Item {
                width: 1
                height: 4
            }

            PlayerSeekBar {
                id: seekBar

                width: parent.width
                player: root.player
                scrubPreview: root.scrubPreview
                formatTime: root.formatTime
                step: root.settings.seekStep
                shortStep: root.shortSkip
            }

            Item {
                width: 1
                height: 2
            }

            // Play, the ten-second steps, the time; at the right the volume,
            // the picture's fit and fullscreen.
            Item {
                width: parent.width
                height: 44

                Row {
                    anchors.verticalCenter: parent.verticalCenter

                    T.AbstractButton {
                        id: playButton

                        anchors.verticalCenter: parent.verticalCenter
                        width: 44
                        height: 44
                        hoverEnabled: true
                        focusPolicy: Qt.TabFocus
                        Accessible.name: root.player.paused ? qsTr("Play") : qsTr("Pause")
                        onClicked: root.player.togglePause()

                        background: Rectangle {
                            radius: 22
                            color: "#ffffff"
                            opacity: playButton.down ? 0.8 : (playButton.hovered ? 0.9 : 1)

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
                                size: 16
                                color: "#000000"
                            }
                        }

                        ToolTip {
                            visible: playButton.hovered
                            text: qsTr("Play or pause")
                        }
                    }

                    Item {
                        width: 14
                        height: 1
                    }

                    PlayerButton {
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "replay10"
                        tip: qsTr("Back 10 seconds")
                        onClicked: root.player.seekRelative(-10)
                    }

                    Item {
                        width: 10
                        height: 1
                    }

                    PlayerButton {
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "forward10"
                        tip: qsTr("Forward 10 seconds")
                        onClicked: root.player.seekRelative(10)
                    }

                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        leftPadding: 14
                        spacing: 7

                        AppText {
                            text: root.formatTime(seekBar.pressed ? seekBar.value : root.player.position)
                            textFormat: Text.PlainText
                            color: Qt.rgba(1, 1, 1, 0.82)
                            font.family: HaloTheme.monoFamily
                            font.pixelSize: 14
                            font.features: { "tnum": 1 }
                        }

                        AppText {
                            text: "/"
                            textFormat: Text.PlainText
                            color: Qt.rgba(1, 1, 1, 0.4)
                            font.family: HaloTheme.monoFamily
                            font.pixelSize: 14
                        }

                        AppText {
                            text: root.formatTime(root.player.duration)
                            textFormat: Text.PlainText
                            color: Qt.rgba(1, 1, 1, 0.4)
                            font.family: HaloTheme.monoFamily
                            font.pixelSize: 14
                            font.features: { "tnum": 1 }
                        }
                    }
                }

                Row {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter

                    // The volume: the glyph mutes, the slider sets it, the figure says it.
                    T.AbstractButton {
                        id: muteButton

                        anchors.verticalCenter: parent.verticalCenter
                        width: 22
                        height: 36
                        hoverEnabled: true
                        focusPolicy: Qt.TabFocus
                        Accessible.name: root.player.muted ? qsTr("Unmute") : qsTr("Mute")
                        onClicked: root.player.muted = !root.player.muted

                        background: FocusRing {
                            controlRadius: 4
                            visible: muteButton.visualFocus
                        }

                        contentItem: Item {
                            Icon {
                                anchors.centerIn: parent
                                set: "player"
                                name: root.player.muted || root.appVolume.volume === 0 ? "volumeOff" : "volume"
                                size: 16
                                color: muteButton.hovered ? "#ffffff" : Qt.rgba(1, 1, 1, 0.8)
                            }
                        }

                        ToolTip {
                            visible: muteButton.hovered
                            text: muteButton.Accessible.name
                        }
                    }

                    Slider {
                        id: volumeSlider

                        anchors.verticalCenter: parent.verticalCenter
                        width: 96 + 20
                        leftPadding: 10
                        rightPadding: 10
                        from: 0
                        to: root.appVolume.maximum
                        value: root.player.muted ? 0 : root.appVolume.volume
                        Accessible.name: qsTr("Volume")
                        onMoved: {
                            root.player.muted = false
                            root.appVolume.setVolume(Math.round(value))
                        }
                    }

                    AppText {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 34
                        text: (root.player.muted ? 0 : Math.round(root.appVolume.volume)) + "%"
                        textFormat: Text.PlainText
                        color: "#ffffff"
                        font.family: HaloTheme.monoFamily
                        font.pixelSize: 14
                        font.features: { "tnum": 1 }
                    }

                    Item {
                        width: 10
                        height: 1
                    }

                    PlayerButton {
                        anchors.verticalCenter: parent.verticalCenter
                        round: false
                        iconSize: 15
                        iconName: root.player.fill ? "fitFill" : "fitContain"
                        tip: root.player.fill ? qsTr("Fit the whole picture") : qsTr("Crop to fill the window")
                        onClicked: root.player.fill = !root.player.fill
                    }

                    Item {
                        width: 10
                        height: 1
                    }

                    PlayerButton {
                        anchors.verticalCenter: parent.verticalCenter
                        round: false
                        iconSize: 15
                        iconName: root.windowFrame.fullscreen ? "exitFullscreen" : "enterFullscreen"
                        tip: root.windowFrame.fullscreen ? qsTr("Leave full screen") : qsTr("Full screen")
                        onClicked: root.windowFrame.toggleFullscreen()
                    }
                }
            }
        }
    }

    // ── Up next ───────────────────────────────────────────────────────────
    // Ready from the chip while the episode plays; at its end it counts down
    // and the next one plays. Its Close leaves the card while playing, and
    // leaves the player once the episode has ended.
    Item {
        id: upNext

        anchors.right: parent.right
        anchors.rightMargin: 26
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 190
        width: 340
        height: upNextColumn.implicitHeight + 32
        visible: root.upNextShown && !root.panelOpen

        Glass {
            anchors.fill: parent
            radius: 10
            backdrop: root.video
            shadow: false
            blurRadius: 28
            ground: "black"
            fill: Qt.rgba(20 / 255, 20 / 255, 24 / 255, 0.66)
            edge: Qt.rgba(1, 1, 1, 0.14)
            shine: Qt.rgba(1, 1, 1, 0.06)
            tinted: true
        }

        // Keeps clicks on the card from pausing the video behind it.
        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            onPositionChanged: root.poke()
        }

        function dismiss() {
            if (root.nextEpisode.counting) {
                root.nextEpisode.cancel()
                root.backRequested()
                return
            }
            root.upNextOpen = false
        }

        Column {
            id: upNextColumn

            x: 16
            y: 16
            width: parent.width - 32

            Item {
                width: parent.width
                height: 22

                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8

                    AppText {
                        text: qsTr("UP NEXT")
                        textFormat: Text.PlainText
                        color: Qt.rgba(1, 1, 1, 0.5)
                        font.family: HaloTheme.monoFamily
                        font.pixelSize: 12
                        font.weight: Font.Bold
                        font.letterSpacing: 1.92
                    }

                    AppText {
                        text: root.nextEpisode.counting ? qsTr("IN %1 S").arg(root.nextEpisode.secondsLeft)
                                                        : qsTr("READY")
                        textFormat: Text.PlainText
                        color: Qt.rgba(1, 1, 1, 0.5)
                        font.family: HaloTheme.monoFamily
                        font.pixelSize: 12
                        font.features: { "tnum": 1 }
                    }
                }

                T.AbstractButton {
                    id: upNextClose

                    anchors.right: parent.right
                    width: 22
                    height: 22
                    hoverEnabled: true
                    focusPolicy: Qt.TabFocus
                    Accessible.name: qsTr("Dismiss")
                    onClicked: upNext.dismiss()

                    background: Rectangle {
                        radius: 4
                        color: upNextClose.hovered ? Qt.rgba(1, 1, 1, 0.1) : "transparent"

                        FocusRing {
                            controlRadius: 4
                            visible: upNextClose.visualFocus
                        }
                    }

                    contentItem: Item {
                        Icon {
                            anchors.centerIn: parent
                            set: "player"
                            name: "x"
                            size: 11
                            color: "#ffffff"
                        }
                    }
                }
            }

            Item {
                width: 1
                height: 12
            }

            Row {
                width: parent.width
                spacing: 12

                ArtImage {
                    width: 104
                    height: 59
                    radius: 6
                    source: root.nextEpisode.thumbnail
                    placeholder: "series"
                }

                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 104 - parent.spacing
                    spacing: 3

                    AppText {
                        text: root.nextEpisode.tag.length > 0 ? root.nextEpisode.tag : qsTr("Next")
                        textFormat: Text.PlainText
                        color: "#ffffff"
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }

                    AppText {
                        width: parent.width
                        elide: Text.ElideRight
                        text: root.nextEpisode.title
                        textFormat: Text.PlainText
                        color: Qt.rgba(1, 1, 1, 0.5)
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 13
                    }
                }
            }

            Item {
                width: 1
                height: 12
            }

            // The countdown: full when the next episode starts.
            Rectangle {
                width: parent.width
                height: 3
                radius: 2
                color: Qt.rgba(1, 1, 1, 0.16)
                clip: true

                Rectangle {
                    width: parent.width * (root.nextEpisode.counting
                        ? Math.max(0, 1 - root.nextEpisode.secondsLeft / root.nextEpisode.countdownSeconds) : 0)
                    height: parent.height
                    color: "#60cdff"

                    Behavior on width {
                        NumberAnimation {
                            duration: 1000
                        }
                    }
                }
            }

            Item {
                width: 1
                height: 12
            }

            Row {
                spacing: 8

                T.AbstractButton {
                    id: upNextDismiss

                    width: dismissLabel.implicitWidth + 28
                    height: 34
                    hoverEnabled: true
                    focusPolicy: Qt.TabFocus
                    Accessible.name: dismissLabel.text
                    onClicked: upNext.dismiss()

                    background: Rectangle {
                        radius: 6
                        color: Qt.rgba(1, 1, 1, upNextDismiss.hovered ? 0.18 : 0.1)

                        FocusRing {
                            controlRadius: 6
                            visible: upNextDismiss.visualFocus
                        }
                    }

                    contentItem: AppText {
                        id: dismissLabel

                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        text: root.nextEpisode.counting ? qsTr("Exit") : qsTr("Close")
                        textFormat: Text.PlainText
                        color: "#ffffff"
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 15
                    }
                }

                Button {
                    kind: Button.Kind.Accent
                    controlHeight: 34
                    iconName: "play"
                    text: qsTr("Play now")
                    onClicked: {
                        root.upNextOpen = false
                        root.nextEpisode.playNow()
                    }
                }
            }
        }
    }

    // ── The Playback panel ────────────────────────────────────────────────
    Loader {
        id: panelLoader

        anchors.fill: parent
        anchors.topMargin: root.topInset
        active: root.panelOpen
        sourceComponent: PlaybackPanel {
            backdrop: root.video
            player: root.player
            tracks: root.tracks
            settings: root.settings
            tab: root.panelTab
            subtitleTab: root.panelSubtitleTab
            onTabRequested: tab => root.panelTab = tab
            onCloseRequested: root.panelTab = ""
            onPoked: root.poke()
        }
    }
}
