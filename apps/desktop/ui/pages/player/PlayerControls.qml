pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The player's controls over the video. At the top the way back and what is
// playing, with the picture's quality medal at the right; at the bottom the
// seek bar between the time played and the time left, and one row of
// controls: play, the ten-second steps and the volume at the left; at the
// right the buttons that open the Subtitles, Audio and Speed menus (each
// saying what is chosen), Up next, the keys, the picture's fit and
// fullscreen. They show while the pointer moves or rests on them, while
// paused, while scrubbing and while a menu is open, and fade after three
// seconds. A click on the video pauses (after a beat, so a double click can
// mean fullscreen instead), or closes the menu that is open.
Item {
    id: root

    required property MpvPlayer player
    required property PlayerTracks tracks
    required property AppVolume appVolume
    required property ScrubPreview scrubPreview
    required property AppWindow windowFrame
    required property SettingsModel settings
    required property NextEpisode nextEpisode
    required property PlayerChapters chapters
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
    /// What going back is called on the cards.
    property string backLabel: qsTr("Back")
    /// The open menu of the control row: `subtitles`, `audio`, `speed`, or empty.
    property string menu: ""
    readonly property bool menuOpen: menu.length > 0
    /// Which page the Subtitles menu opens on: `tracks` or `style`.
    property string subtitlePage: "tracks"
    /// The card of the player's keys is up.
    property bool shortcutsOpen: false
    /// The clock at the seek bar's right says the time left; else the length.
    property bool showRemaining: true
    /// What went wrong with a choice in a menu, until dismissed.
    property string notice: ""
    /// The Up next card was opened from its button.
    property bool upNextOpen: false
    /// The Up next card shows: opened from its button, or counting down at the end.
    readonly property bool upNextShown: nextEpisode.available && (upNextOpen || nextEpisode.counting)

    /// Set (`title`, `text`, `canRetry`) when the link answered with a clip
    /// that says the file is not ready (`PlaybackSession.notReady`).
    property var notReady: ({})
    /// Why the server does not let this play here now (`PlaybackSession.refusal`).
    property var refusal: ({})
    /// This video's sources can be offered again (it came from a sources
    /// sheet; a pasted link did not).
    property bool canChooseSource: false

    // Whatever way the player was left, the next video opens with nothing
    // of this one's over it.
    onVisibleChanged: {
        if (visible)
            return
        menu = ""
        shortcutsOpen = false
        upNextOpen = false
        notice = ""
    }

    /// Asks to leave the player.
    signal takeOverRequested(string screenId)
    signal backRequested()
    /// Asks for the link that was not ready, once more.
    signal retryRequested()
    /// Asks to leave the player for this video's sources.
    signal chooseSourceRequested()

    // A pointer resting on the controls, or dragging the volume, keeps them:
    // only the picture's own area times out.
    readonly property bool controlsShown: pinned || player.paused || hideTimer.running || seekBar.pressed
                                          || seekBar.previewing || menuOpen || shortcutsOpen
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

    /// Opens the menu `name`, or closes it when it is open.
    function toggleMenu(name) {
        menu = menu === name ? "" : name
        if (menuOpen)
            upNextOpen = false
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

    // Another file, without chapters: its menu would be an empty box.
    Connections {
        target: root.chapters

        function onChanged() {
            if (root.menu === "chapters" && root.chapters.chapters.length === 0)
                root.menu = ""
        }
    }

    // The video plays on behind it: the note goes by itself, unless another
    // notice has taken its place.
    function showPassingNotice(text: string) {
        root.notice = text
        passingNoticeTimer.text = text
        passingNoticeTimer.restart()
    }

    Connections {
        target: root.player

        function onFellBackToSoftware() {
            root.showPassingNotice(qsTr("Switched to software decoding"))
        }
    }

    Timer {
        id: passingNoticeTimer

        property string text: ""

        interval: 6000
        onTriggered: {
            if (root.notice === text)
                root.notice = ""
        }
    }

    Connections {
        target: root.nextEpisode

        function onChanged() {
            // A new episode starts with the card put away; the end closes the
            // menu so the countdown is seen.
            if (!root.nextEpisode.available)
                root.upNextOpen = false
            if (root.nextEpisode.counting)
                root.menu = ""
        }

        function onHeldBack(notice: var) {
            root.showPassingNotice(notice.title)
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
            if (root.menuOpen) {
                root.menu = ""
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
    Shortcut { sequence: "?"; enabled: root.visible; onActivated: root.shortcutsOpen = !root.shortcutsOpen }
    // Escape peels one layer: the keys' card; what is open inside a menu (a
    // language's versions, its second page), then the menu; then fullscreen.
    Shortcut {
        sequence: "Escape"
        enabled: root.visible && (root.shortcutsOpen || root.menuOpen || root.windowFrame.fullscreen)
        onActivated: {
            if (root.shortcutsOpen) {
                root.shortcutsOpen = false
                return
            }
            if (root.menuOpen) {
                const open = menuLoader.item as PlayerMenu
                if (!open || !open.peel())
                    root.menu = ""
                return
            }
            root.windowFrame.fullscreen = false
        }
    }

    // ── Over the picture, whether or not the controls show ────────────────

    // Above the pointer's area that pauses, so their buttons take the click.

    // The source could not be played: say so, and offer the sources again.
    PlayerAlertCard {
        anchors.centerIn: parent
        visible: root.player.playbackError.length > 0
        title: qsTr("Playback stopped")
        text: root.player.playbackError
        canChooseAnother: root.canChooseSource
        onChooseAnotherRequested: root.chooseSourceRequested()
    }

    // The link answered with a clip that says the file is not ready: it was
    // not played. Try again asks the link once more.
    PlayerAlertCard {
        anchors.centerIn: parent
        visible: root.notReady.title !== undefined
        title: root.notReady.title || ""
        text: root.notReady.text || ""
        canRetry: root.notReady.canRetry === true
        canChooseAnother: root.canChooseSource
        onRetryRequested: root.retryRequested()
        onChooseAnotherRequested: root.chooseSourceRequested()
    }

    // The account's plan does not let this play here now, or another of its
    // screens took over; the server words it and names the ways on.
    PlayerAlertCard {
        objectName: "refusalCard"
        anchors.centerIn: parent
        visible: root.refusal.title !== undefined
        iconName: root.refusal.kind === "screens" ? "tv" : "clock"
        title: root.refusal.title || ""
        text: root.refusal.text || ""
        takeOvers: root.refusal.takeOvers || []
        backLabel: root.canGoBack ? root.backLabel : ""
        canChooseAnother: false
        onTakeOverRequested: screenId => root.takeOverRequested(screenId)
        onBackRequested: root.backRequested()
    }

    // The episode ended and the account cannot play the next one now.
    PlayerAlertCard {
        objectName: "nextEpisodeCard"
        anchors.centerIn: parent
        visible: root.nextEpisode.notice.title !== undefined && root.refusal.title === undefined
        iconName: "clock"
        title: root.nextEpisode.notice.title || ""
        text: root.nextEpisode.notice.text || ""
        backLabel: root.canGoBack ? root.backLabel : ""
        canChooseAnother: false
        onBackRequested: root.backRequested()
    }

    // A choice in a menu that could not be carried out.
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
                                        && root.refusal.title === undefined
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
                 && root.refusal.title === undefined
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
    // with the controls.
    QualityMedal {
        anchors.right: parent.right
        anchors.rightMargin: 24
        y: root.topInset + 18 + (36 - height) / 2
        visible: root.settings.qualityBadge && root.quality.plate !== undefined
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
            id: bottomBar

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: 24
            anchors.rightMargin: 24
            anchors.bottomMargin: 14
            spacing: 2

            HoverHandler {
                id: bottomBarHover
            }

            // The seek bar, between the time played and, at its right, the
            // time left or the whole length (a click switches them).
            Item {
                width: parent.width
                height: seekBar.implicitHeight

                TextMetrics {
                    id: clockWidth

                    font.family: HaloTheme.monoFamily
                    font.pixelSize: 13
                    text: "\u2212" + root.formatTime(root.player.duration)
                }

                AppText {
                    id: playedTime

                    anchors.verticalCenter: parent.verticalCenter
                    width: clockWidth.advanceWidth + 4
                    text: root.formatTime(seekBar.pressed ? seekBar.value : root.player.position)
                    textFormat: Text.PlainText
                    color: Qt.rgba(1, 1, 1, 0.86)
                    font.family: HaloTheme.monoFamily
                    font.pixelSize: 13
                    font.features: { "tnum": 1 }
                }

                PlayerSeekBar {
                    id: seekBar

                    anchors.left: playedTime.right
                    anchors.right: endTime.left
                    anchors.verticalCenter: parent.verticalCenter
                    player: root.player
                    scrubPreview: root.scrubPreview
                    chapters: root.chapters
                    formatTime: root.formatTime
                    step: root.settings.seekStep
                    shortStep: root.shortSkip
                }

                T.AbstractButton {
                    id: endTime

                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: clockWidth.advanceWidth + 4
                    height: 28
                    hoverEnabled: true
                    focusPolicy: Qt.TabFocus
                    Accessible.name: root.showRemaining ? qsTr("Time left. Show the length instead")
                                                        : qsTr("Length. Show the time left instead")
                    onClicked: root.showRemaining = !root.showRemaining

                    background: FocusRing {
                        controlRadius: 4
                        visible: endTime.visualFocus
                    }

                    contentItem: AppText {
                        horizontalAlignment: Text.AlignRight
                        verticalAlignment: Text.AlignVCenter
                        text: root.showRemaining
                              ? "\u2212" + root.formatTime(Math.max(0, root.player.duration - root.player.position))
                              : root.formatTime(root.player.duration)
                        textFormat: Text.PlainText
                        color: Qt.rgba(1, 1, 1, endTime.hovered ? 0.9 : 0.62)
                        font.family: HaloTheme.monoFamily
                        font.pixelSize: 13
                        font.features: { "tnum": 1 }
                        PixelAlign.enabled: true
                        PixelAlign.baseline: true
                    }
                }
            }

            // Play, the ten-second steps and the volume; at the right the
            // menus, Up next, the keys, the picture's fit and fullscreen.
            Item {
                id: controlRow

                // A narrow window keeps the menus' glyphs and drops their words.
                readonly property bool compact: width < 900

                width: parent.width
                height: 44

                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2

                    PlayerButton {
                        id: playButton

                        anchors.verticalCenter: parent.verticalCenter
                        width: 44
                        height: 44
                        round: false
                        iconName: root.player.paused ? "play" : "pause"
                        iconSize: 18
                        tip: root.player.paused ? qsTr("Play") : qsTr("Pause")
                        onClicked: root.player.togglePause()
                    }

                    PlayerButton {
                        anchors.verticalCenter: parent.verticalCenter
                        round: false
                        iconName: "replay10"
                        iconSize: 18
                        tip: qsTr("Back 10 seconds")
                        onClicked: root.player.seekRelative(-10)
                    }

                    PlayerButton {
                        anchors.verticalCenter: parent.verticalCenter
                        round: false
                        iconName: "forward10"
                        iconSize: 18
                        tip: qsTr("Forward 10 seconds")
                        onClicked: root.player.seekRelative(10)
                    }

                    // The volume: the glyph mutes, the slider sets it.
                    PlayerButton {
                        anchors.verticalCenter: parent.verticalCenter
                        round: false
                        iconName: root.player.muted || root.appVolume.volume === 0 ? "volumeOff" : "volume"
                        iconSize: 18
                        tip: root.player.muted ? qsTr("Unmute") : qsTr("Mute")
                        onClicked: root.player.muted = !root.player.muted
                    }

                    Slider {
                        id: volumeSlider

                        anchors.verticalCenter: parent.verticalCenter
                        width: 88 + 20
                        leftPadding: 10
                        rightPadding: 10
                        edgeToEdge: true
                        from: 0
                        to: root.appVolume.maximum
                        value: root.player.muted ? 0 : root.appVolume.volume
                        Accessible.name: qsTr("Volume")
                        onMoved: {
                            root.player.muted = false
                            root.appVolume.setVolume(Math.round(value))
                        }
                    }
                }

                Row {
                    id: menuButtons

                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2

                    PlayerLabelButton {
                        id: subtitlesButton

                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "captions"
                        tip: qsTr("Subtitles")
                        label: controlRow.compact ? ""
                               : (root.tracks.activeSubtitleLabel.length > 0 ? root.tracks.activeSubtitleLabel : qsTr("Off"))
                        on: root.menu === "subtitles"
                        onClicked: root.toggleMenu("subtitles")
                    }

                    PlayerLabelButton {
                        id: audioButton

                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "audio"
                        tip: qsTr("Audio")
                        label: controlRow.compact ? ""
                               : (root.tracks.activeAudioLabel.length > 0 ? root.tracks.activeAudioLabel : qsTr("Default"))
                        on: root.menu === "audio"
                        onClicked: root.toggleMenu("audio")
                    }

                    PlayerLabelButton {
                        id: speedButton

                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "speed"
                        tip: qsTr("Speed")
                        label: controlRow.compact ? "" : root.speedLabel
                        on: root.menu === "speed"
                        onClicked: root.toggleMenu("speed")
                    }

                    PlayerLabelButton {
                        id: chaptersButton

                        objectName: "chaptersButton"
                        anchors.verticalCenter: parent.verticalCenter
                        visible: root.chapters.chapters.length > 0
                        iconName: "list"
                        tip: qsTr("Chapters")
                        on: root.menu === "chapters"
                        onClicked: root.toggleMenu("chapters")
                    }

                    PlayerLabelButton {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: root.nextEpisode.available
                        iconName: "next"
                        tip: root.nextEpisode.tag.length > 0
                             ? qsTr("Up next: %1").arg((root.nextEpisode.tag + " " + root.nextEpisode.title).trim())
                             : qsTr("Up next")
                        label: controlRow.compact ? "" : qsTr("Next")
                        on: root.upNextShown
                        onClicked: {
                            root.menu = ""
                            root.upNextOpen = !root.upNextOpen
                        }
                    }

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 13
                        height: 20
                        color: "transparent"

                        Rectangle {
                            anchors.centerIn: parent
                            width: PixelAlign.grid.pixels(1)
                            height: parent.height
                            color: Qt.rgba(1, 1, 1, 0.18)
                        }
                    }

                    PlayerButton {
                        anchors.verticalCenter: parent.verticalCenter
                        round: false
                        iconName: "keyboard"
                        iconSize: 18
                        tip: qsTr("Keyboard shortcuts")
                        onClicked: root.shortcutsOpen = true
                    }

                    PlayerButton {
                        anchors.verticalCenter: parent.verticalCenter
                        round: false
                        iconSize: 15
                        iconName: root.player.fill ? "fitFill" : "fitContain"
                        tip: root.player.fill ? qsTr("Fit the whole picture") : qsTr("Crop to fill the window")
                        onClicked: root.player.fill = !root.player.fill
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
    // Ready from its button while the episode plays; at its end it counts
    // down, along a line at its foot, and the next one plays. Close leaves
    // the card while playing; Exit leaves the player once the episode has
    // ended.
    Item {
        id: upNext

        anchors.right: parent.right
        anchors.rightMargin: 24
        anchors.bottom: parent.bottom
        anchors.bottomMargin: bottomBar.height + 14 + 12
        width: 400
        height: upNextColumn.implicitHeight + 32
        visible: root.upNextShown && !root.menuOpen

        Glass {
            anchors.fill: parent
            radius: 14
            backdrop: root.video
            blurRadius: 28
            ground: "black"
            fill: Qt.rgba(20 / 255, 21 / 255, 27 / 255, 0.86)
            edge: Qt.rgba(1, 1, 1, 0.12)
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
            spacing: 16

            Row {
                width: parent.width
                spacing: 16

                ArtImage {
                    width: 160
                    height: 90
                    radius: 8
                    source: root.nextEpisode.thumbnail
                    placeholder: "series"
                }

                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 160 - parent.spacing
                    spacing: 5

                    AppText {
                        width: parent.width
                        elide: Text.ElideRight
                        text: root.nextEpisode.tag.length > 0 ? qsTr("UP NEXT · %1").arg(root.nextEpisode.tag)
                                                              : qsTr("UP NEXT")
                        textFormat: Text.PlainText
                        color: Qt.rgba(1, 1, 1, 0.55)
                        font.family: HaloTheme.monoFamily
                        font.pixelSize: 11
                        font.weight: Font.Bold
                        font.letterSpacing: 1.54
                    }

                    AppText {
                        width: parent.width
                        maximumLineCount: 2
                        wrapMode: Text.WordWrap
                        elide: Text.ElideRight
                        text: root.nextEpisode.title.length > 0 ? root.nextEpisode.title : qsTr("Next episode")
                        textFormat: Text.PlainText
                        color: "#ffffff"
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 18
                        font.weight: Font.DemiBold
                    }

                    AppText {
                        visible: root.nextEpisode.counting
                        text: qsTr("Plays in %1 s").arg(root.nextEpisode.secondsLeft)
                        textFormat: Text.PlainText
                        color: Qt.rgba(1, 1, 1, 0.62)
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 13
                        font.features: { "tnum": 1 }
                    }
                }
            }

            Row {
                width: parent.width
                spacing: 8

                T.AbstractButton {
                    id: playNext

                    width: (parent.width - parent.spacing) / 2
                    height: 40
                    hoverEnabled: true
                    focusPolicy: Qt.TabFocus
                    Accessible.name: qsTr("Play now")
                    onClicked: {
                        root.upNextOpen = false
                        root.nextEpisode.playNow()
                    }

                    background: Rectangle {
                        radius: 8
                        color: "#ffffff"
                        opacity: playNext.down ? 0.8 : (playNext.hovered ? 0.9 : 1)

                        FocusRing {
                            controlRadius: 8
                            visible: playNext.visualFocus
                        }
                    }

                    contentItem: Item {
                        Row {
                            anchors.centerIn: parent
                            spacing: 8

                            Icon {
                                anchors.verticalCenter: parent.verticalCenter
                                set: "player"
                                name: "play"
                                size: 12
                                color: "#0a0c11"
                            }

                            AppText {
                                anchors.verticalCenter: parent.verticalCenter
                                text: qsTr("Play now")
                                textFormat: Text.PlainText
                                color: "#0a0c11"
                                font.family: HaloTheme.sansFamily
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                                PixelAlign.enabled: true
                                PixelAlign.baseline: true
                            }
                        }
                    }
                }

                T.AbstractButton {
                    id: upNextDismiss

                    width: (parent.width - parent.spacing) / 2
                    height: 40
                    hoverEnabled: true
                    focusPolicy: Qt.TabFocus
                    Accessible.name: dismissLabel.text
                    onClicked: upNext.dismiss()

                    background: Rectangle {
                        radius: 8
                        color: Qt.rgba(1, 1, 1, upNextDismiss.down ? 0.18 : (upNextDismiss.hovered ? 0.13 : 0.08))

                        FocusRing {
                            controlRadius: 8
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
                        font.pixelSize: 14
                        PixelAlign.enabled: true
                        PixelAlign.baseline: true
                    }
                }
            }
        }

        // The countdown: full when the next episode starts.
        Item {
            anchors.fill: parent
            visible: root.nextEpisode.counting

            Rectangle {
                anchors.bottom: parent.bottom
                x: 14
                width: parent.width - 28
                height: 3
                radius: 1.5
                color: Qt.rgba(1, 1, 1, 0.1)

                Rectangle {
                    width: parent.width * Math.max(0, 1 - root.nextEpisode.secondsLeft / root.nextEpisode.countdownSeconds)
                    height: parent.height
                    radius: 1.5
                    color: "#60cdff"

                    Behavior on width {
                        NumberAnimation {
                            duration: 1000
                        }
                    }
                }
            }
        }
    }

    // ── The menus of the control row ──────────────────────────────────────
    // Opened above their button, kept inside the window: at most 480 tall,
    // and never taller than the room between the top bar and the seek bar.
    // Longer lists scroll.
    Loader {
        id: menuLoader

        readonly property Item button: root.menu === "subtitles" ? subtitlesButton
                                      : root.menu === "audio" ? audioButton
                                      : root.menu === "speed" ? speedButton
                                      : root.menu === "chapters" ? chaptersButton : null
        readonly property real maxHeight: Math.max(160, Math.min(480, bottomBar.y - root.topInset - 72))

        active: root.menuOpen
        readonly property PlayerMenu menuItem: item as PlayerMenu

        width: menuItem ? menuItem.implicitWidth : 0
        height: menuItem ? menuItem.implicitHeight : 0
        // Its right edge under its button's, within the window.
        x: button ? Math.max(12, Math.min(root.width - width - 12,
                                          bottomBar.x + menuButtons.x + button.x + button.width - width))
                  : 0
        y: bottomBar.y - height - 8
        sourceComponent: root.menu === "subtitles" ? subtitlesMenu
                         : root.menu === "audio" ? audioMenu
                         : root.menu === "chapters" ? chaptersMenu : speedMenu
        onLoaded: menuItem.forceActiveFocus()
    }

    Component {
        id: subtitlesMenu

        SubtitlesMenu {
            backdrop: root.video
            tracks: root.tracks
            settings: root.settings
            controls: PlayerPolicy.subtitleControls(root.tracks.activeSubtitleCodec,
                                                    root.settings.subtitleTrackStyling)
            page: root.subtitlePage
            maxHeight: menuLoader.maxHeight
            onPoked: root.poke()
        }
    }

    Component {
        id: audioMenu

        AudioMenu {
            backdrop: root.video
            tracks: root.tracks
            maxHeight: menuLoader.maxHeight
            onPoked: root.poke()
        }
    }

    Component {
        id: speedMenu

        SpeedMenu {
            backdrop: root.video
            player: root.player
            maxHeight: menuLoader.maxHeight
            onPoked: root.poke()
        }
    }

    Component {
        id: chaptersMenu

        ChaptersMenu {
            backdrop: root.video
            chapters: root.chapters
            position: root.player.position
            formatTime: root.formatTime
            maxHeight: menuLoader.maxHeight
            onPoked: root.poke()
            onChapterChosen: seconds => {
                root.menu = ""
                root.poke()
                root.player.seekAbsolute(seconds)
            }
        }
    }

    // ── The keys ──────────────────────────────────────────────────────────
    Loader {
        anchors.fill: parent
        anchors.topMargin: root.topInset
        active: root.shortcutsOpen
        sourceComponent: ShortcutsCard {
            backdrop: root.video
            seekStep: root.settings.seekStep
            shortStep: root.shortSkip
            onCloseRequested: root.shortcutsOpen = false
        }
    }
}
