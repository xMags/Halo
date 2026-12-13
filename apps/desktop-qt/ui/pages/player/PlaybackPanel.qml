pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The Playback panel: a 400 px sheet at the right with the audio tracks and
// their delay, the subtitles (which track, and how it looks) and the speed.
// Everything here applies to the playing file at once; nothing reloads. A
// click on the dimmed video beside it closes it.
Item {
    id: root

    required property MpvPlayer player
    required property PlayerTracks tracks
    required property SettingsModel settings
    /// `audio`, `subtitles` or `speed`.
    property string tab: "audio"
    /// `tracks` or `appearance`, inside the subtitles tab.
    property string subtitleTab: "tracks"
    /// The add-on rows whose variants are listed, by `addonId/lang`.
    property string expandedRow: ""
    /// The video, which the sheet's glass frosts; none for a plain sheet.
    property Item backdrop: null

    readonly property var tabs: ["audio", "subtitles", "speed"]
    readonly property var speeds: [
        { rate: 0.75, note: qsTr("25% slower") },
        { rate: 1, note: qsTr("Normal") },
        { rate: 1.25, note: qsTr("25% faster") },
        { rate: 1.5, note: qsTr("50% faster") },
        { rate: 1.75, note: qsTr("75% faster") },
        { rate: 2, note: qsTr("Double") }
    ]
    readonly property var outlines: [qsTr("None"), qsTr("Thin"), qsTr("Normal"), qsTr("Thick")]
    readonly property var fontFamilies: ["", "Inter", "Source Serif 4", "JetBrains Mono"]
    readonly property var fontLabels: [qsTr("Default"), "Inter", qsTr("Serif"), qsTr("Mono")]
    readonly property var controls: PlayerPolicy.subtitleControls(root.tracks.activeSubtitleCodec,
                                                                  root.settings.subtitleTrackStyling)
    readonly property var embeddedSubtitles: root.tracks.subtitles.filter(entry => entry.id !== 0 && !entry.addon)

    signal closeRequested()
    /// A tab was chosen: the owner keeps which one is open.
    signal tabRequested(string tab)
    /// The pointer moved over the panel: the controls stay up.
    signal poked()

    // The dimmed video beside the panel: a click there closes it.
    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(4 / 255, 5 / 255, 8 / 255, 0.5)

        MouseArea {
            anchors.fill: parent
            onClicked: root.closeRequested()
        }
    }

    Item {
        id: sheet

        anchors.top: parent.top
        anchors.bottom: parent.bottom
        x: parent.width - width + slide.offset
        width: Math.min(400, parent.width)
        opacity: slide.shown

        // Frosted video, taking its colour. Past the window's right edge by
        // its radius, so only the left corners are rounded in view.
        Glass {
            width: parent.width + radius
            height: parent.height
            radius: 22
            backdrop: root.backdrop
            shadow: false
            blurRadius: 32
            ground: "black"
            fill: Qt.rgba(28 / 255, 28 / 255, 32 / 255, root.backdrop ? 0.72 : 0.94)
            edge: "transparent"
            shine: "transparent"
            tinted: true
        }

        // Comes in from the right as it opens.
        QtObject {
            id: slide

            property real offset: 24
            property real shown: 0
        }

        Component.onCompleted: openMotion.start()

        ParallelAnimation {
            id: openMotion

            NumberAnimation {
                target: slide
                property: "offset"
                from: 24
                to: 0
                duration: 200
                easing.type: Easing.OutCubic
            }
            NumberAnimation {
                target: slide
                property: "shown"
                from: 0
                to: 1
                duration: 200
                easing.type: Easing.OutCubic
            }
        }

        // The hairline along its left edge.
        Rectangle {
            width: PixelAlign.grid.pixels(1)
            height: parent.height - 44
            y: 22
            color: Qt.rgba(1, 1, 1, 0.1)
        }

        // Keeps the pointer's clicks and the controls' timer inside the sheet.
        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            onPositionChanged: root.poked()
        }

        Column {
            id: head

            x: 22
            y: 22
            width: parent.width - 44

            Item {
                width: parent.width
                height: Math.max(titles.implicitHeight, 30)

                Column {
                    id: titles

                    width: parent.width - 30 - 12
                    spacing: 3

                    AppText {
                        text: qsTr("Playback")
                        textFormat: Text.PlainText
                        color: "#ffffff"
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 20
                        font.weight: Font.DemiBold
                    }

                    AppText {
                        text: qsTr("Applies live: nothing reloads")
                        textFormat: Text.PlainText
                        color: Qt.rgba(1, 1, 1, 0.56)
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 14
                    }
                }

                T.AbstractButton {
                    id: close

                    anchors.right: parent.right
                    width: 30
                    height: 30
                    hoverEnabled: true
                    focusPolicy: Qt.TabFocus
                    Accessible.name: qsTr("Close panel")
                    onClicked: root.closeRequested()

                    background: Rectangle {
                        radius: 4
                        color: close.hovered ? Qt.rgba(1, 1, 1, 0.1) : "transparent"

                        FocusRing {
                            controlRadius: 4
                            visible: close.visualFocus
                        }
                    }

                    contentItem: Item {
                        Icon {
                            anchors.centerIn: parent
                            set: "player"
                            name: "x"
                            size: 13
                            color: "#ffffff"
                        }
                    }

                    ToolTip {
                        visible: close.hovered
                        text: close.Accessible.name
                    }
                }
            }

            Item {
                width: 1
                height: 16
            }

            PanelTray {
                width: parent.width
                labels: [qsTr("Audio"), qsTr("Subtitles"), qsTr("Speed")]
                currentIndex: root.tabs.indexOf(root.tab)
                onActivated: index => root.tabRequested(root.tabs[index])
            }
        }

        Flickable {
            id: body

            x: 22
            y: head.y + head.height + 18
            width: parent.width - 44
            height: parent.height - y - 22
            contentWidth: width
            contentHeight: page.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            clip: true

            SmoothWheel {
                flickable: body
            }

            Column {
                id: page

                width: body.width

                // ── Audio ────────────────────────────────────────────────
                Column {
                    width: parent.width
                    visible: root.tab === "audio"

                    PanelKicker {
                        text: qsTr("IN THIS FILE")
                        bottomPadding: 10
                    }

                    PanelHint {
                        visible: root.tracks.audio.length === 0
                        text: qsTr("This file reports no audio tracks yet.")
                    }

                    Repeater {
                        model: root.tracks.audio

                        PanelTrackRow {
                            required property var modelData

                            width: page.width
                            title: modelData.title
                            note: modelData.note
                            badge: modelData.codec
                            active: modelData.selected
                            onClicked: root.tracks.selectAudio(modelData.id)
                        }
                    }

                    Item {
                        width: 1
                        height: 11
                    }

                    PanelStepper {
                        width: parent.width
                        title: qsTr("Audio delay")
                        note: qsTr("50 ms steps · tap the value to reset")
                        value: root.tracks.audioDelay
                        onChangeRequested: seconds => root.tracks.setAudioDelay(seconds)
                    }
                }

                // ── Subtitles ────────────────────────────────────────────
                Column {
                    width: parent.width
                    visible: root.tab === "subtitles"

                    PanelTray {
                        width: parent.width
                        labels: [qsTr("Tracks"), qsTr("Appearance")]
                        currentIndex: root.subtitleTab === "tracks" ? 0 : 1
                        onActivated: index => root.subtitleTab = index === 0 ? "tracks" : "appearance"
                    }

                    Item {
                        width: 1
                        height: 16
                    }

                    // Which track.
                    Column {
                        width: parent.width
                        visible: root.subtitleTab === "tracks"

                        AppText {
                            width: parent.width
                            bottomPadding: 10
                            visible: root.tracks.addonState === "done" && !root.tracks.hashMatched
                                     && root.tracks.addonSubtitles.length > 0
                            wrapMode: Text.Wrap
                            text: qsTr("Couldn't fingerprint this stream, so add-on results may be off-sync.")
                            textFormat: Text.PlainText
                            color: "#fce100"
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 13
                        }

                        PanelKicker {
                            text: qsTr("IN THIS FILE")
                            bottomPadding: 10
                        }

                        PanelTrackRow {
                            width: parent.width
                            title: qsTr("Off")
                            note: qsTr("No subtitles")
                            active: root.tracks.subtitles.length > 0 && root.tracks.subtitles[0].selected
                            onClicked: root.tracks.selectSubtitle(0)
                        }

                        // The file's own tracks only: the add-ons' are listed
                        // below, where their variants can be told apart.
                        Repeater {
                            model: root.embeddedSubtitles

                            PanelTrackRow {
                                required property var modelData

                                width: page.width
                                title: modelData.title
                                note: modelData.note
                                badge: modelData.codec
                                active: modelData.selected
                                onClicked: root.tracks.selectSubtitle(modelData.id)
                            }
                        }

                        PanelHint {
                            visible: root.tracks.hiddenFileSubtitles > 0
                            topPadding: 6
                            text: qsTr("%1 in other languages hidden by Settings.").arg(root.tracks.hiddenFileSubtitles)
                        }

                        PanelKicker {
                            text: qsTr("FROM ADD-ONS")
                            topPadding: 15
                            bottomPadding: 10
                        }

                        PanelHint {
                            visible: root.tracks.addonState === "none"
                            text: qsTr("Not available for this video.")
                        }

                        Row {
                            visible: root.tracks.addonState === "searching"
                            spacing: 8

                            Spinner {
                                anchors.verticalCenter: parent.verticalCenter
                                size: 14
                            }

                            PanelHint {
                                anchors.verticalCenter: parent.verticalCenter
                                text: qsTr("Searching add-ons…")
                            }
                        }

                        PanelHint {
                            visible: root.tracks.addonState === "done" && root.tracks.addonSubtitles.length === 0
                            text: root.tracks.hiddenAddonSubtitles > 0
                                  ? qsTr("None in your languages. %1 in other languages hidden by Settings.").arg(root.tracks.hiddenAddonSubtitles)
                                  : qsTr("No external subtitles found.")
                        }

                        Repeater {
                            model: root.tracks.addonSubtitles

                            Column {
                                id: addonGroup

                                required property var modelData

                                width: page.width

                                Repeater {
                                    model: addonGroup.modelData.languages

                                    Column {
                                        id: languageRow

                                        required property var modelData

                                        readonly property string rowKey: addonGroup.modelData.addonId + "/" + modelData.lang
                                        readonly property var variants: modelData.variants
                                        readonly property int activeIndex: variants.findIndex(variant => variant.selected)

                                        width: page.width

                                        PanelTrackRow {
                                            width: parent.width
                                            title: languageRow.modelData.label
                                            note: {
                                                let line = addonGroup.modelData.addonName
                                                if (languageRow.variants.length > 1) {
                                                    line += languageRow.activeIndex >= 0
                                                        ? qsTr(" · variant %1 of %2").arg(languageRow.activeIndex + 1).arg(languageRow.variants.length)
                                                        : qsTr(" · %1 variants").arg(languageRow.variants.length)
                                                }
                                                return line
                                            }
                                            badge: root.tracks.hashMatched ? qsTr("HASH MATCH") : qsTr("NAME MATCH")
                                            badgeGood: root.tracks.hashMatched
                                            active: languageRow.activeIndex >= 0
                                            expandable: languageRow.variants.length > 1
                                            expanded: root.expandedRow === languageRow.rowKey
                                            // The row takes the add-on's own best pick.
                                            onClicked: root.tracks.selectSubtitle(languageRow.variants[0].id)
                                            onExpandToggled: root.expandedRow = root.expandedRow === languageRow.rowKey ? "" : languageRow.rowKey
                                        }

                                        Repeater {
                                            model: root.expandedRow === languageRow.rowKey ? languageRow.variants : []

                                            PanelTrackRow {
                                                required property var modelData
                                                required property int index

                                                width: page.width
                                                indent: true
                                                title: qsTr("Variant %1").arg(index + 1)
                                                note: modelData.key
                                                active: modelData.selected
                                                onClicked: root.tracks.selectSubtitle(modelData.id)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // How it looks.
                    Column {
                        width: parent.width
                        visible: root.subtitleTab === "appearance"
                        spacing: 12

                        PanelCard {
                            width: parent.width

                            Item {
                                width: parent.width
                                height: sizeTitle.implicitHeight

                                PanelCardTitle {
                                    id: sizeTitle

                                    text: qsTr("Size")
                                }

                                AppText {
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: root.settings.subtitleScale + "%"
                                    textFormat: Text.PlainText
                                    color: "#ffffff"
                                    font.family: HaloTheme.monoFamily
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                }
                            }

                            PanelHint {
                                width: parent.width
                                font.pixelSize: 13
                                color: Qt.rgba(1, 1, 1, 0.5)
                                text: root.controls.bitmap ? qsTr("Bitmap track, scaled but not restyled")
                                                           : qsTr("mpv sub-scale, live")
                            }

                            Slider {
                                width: parent.width
                                topPadding: 8
                                from: 50
                                to: 200
                                stepSize: 5
                                snapMode: T.Slider.SnapAlways
                                value: root.settings.subtitleScale
                                Accessible.name: qsTr("Subtitle size")
                                onMoved: root.settings.setSubtitleScale(Math.round(value))
                            }

                            Item {
                                width: parent.width
                                height: 18

                                PanelTick {
                                    text: "50"
                                }

                                PanelTick {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: "100"
                                }

                                PanelTick {
                                    anchors.right: parent.right
                                    text: "200"
                                }
                            }
                        }

                        PanelStepper {
                            width: parent.width
                            title: qsTr("Delay")
                            note: qsTr("Shifts the track against the picture")
                            value: root.tracks.subtitleDelay
                            onChangeRequested: seconds => root.tracks.setSubtitleDelay(seconds)
                        }

                        PanelCard {
                            width: parent.width

                            PanelCardTitle {
                                text: qsTr("Outline")
                            }

                            Item {
                                width: 1
                                height: 5
                            }

                            PanelTray {
                                width: parent.width
                                enabled: root.controls.looks
                                fontSize: 14
                                labels: root.outlines
                                currentIndex: root.settings.subtitleOutline
                                onActivated: index => root.settings.setSubtitleOutline(index)
                            }

                            Item {
                                width: parent.width
                                height: 14 + shadowToggle.implicitHeight

                                PanelCardTitle {
                                    anchors.bottom: parent.bottom
                                    anchors.bottomMargin: (shadowToggle.implicitHeight - implicitHeight) / 2
                                    text: qsTr("Shadow")
                                }

                                Toggle {
                                    id: shadowToggle

                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    enabled: root.controls.looks
                                    checked: root.settings.subtitleShadow
                                    Accessible.name: qsTr("Subtitle shadow")
                                    onToggled: root.settings.setSubtitleShadow(checked)
                                }
                            }
                        }

                        PanelCard {
                            width: parent.width

                            Item {
                                width: parent.width
                                height: stylingToggle.implicitHeight

                                PanelCardTitle {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: qsTr("Track styling")
                                }

                                Toggle {
                                    id: stylingToggle

                                    anchors.right: parent.right
                                    enabled: root.controls.trackStyling
                                    checked: root.settings.subtitleTrackStyling
                                    Accessible.name: qsTr("Keep a styled track's own look")
                                    onToggled: root.settings.setSubtitleTrackStyling(checked)
                                }
                            }

                            PanelHint {
                                width: parent.width
                                wrapMode: Text.Wrap
                                font.pixelSize: 13
                                color: Qt.rgba(1, 1, 1, 0.5)
                                text: root.controls.note
                            }

                            Item {
                                width: 1
                                height: 9
                            }

                            PanelTray {
                                width: parent.width
                                enabled: root.controls.looks
                                fontSize: 14
                                labels: root.fontLabels
                                currentIndex: Math.max(0, root.fontFamilies.indexOf(root.settings.subtitleFont))
                                onActivated: index => root.settings.setSubtitleFont(root.fontFamilies[index])
                            }
                        }

                        SubtitlePreview {
                            width: parent.width
                            scalePercent: root.settings.subtitleScale
                            outlineStep: root.settings.subtitleOutline
                            shadow: root.settings.subtitleShadow
                            family: root.settings.subtitleFont
                            textColor: root.settings.subtitleColors[root.settings.subtitleColor].color
                            background: root.settings.subtitleBackground
                            sample: qsTr("They kept the antenna pointed at nothing for eleven years.")
                        }
                    }
                }

                // ── Speed ────────────────────────────────────────────────
                Column {
                    width: parent.width
                    visible: root.tab === "speed"
                    spacing: 14

                    Grid {
                        id: speedGrid

                        width: parent.width
                        columns: 3
                        spacing: 8

                        Repeater {
                            model: root.speeds

                            T.AbstractButton {
                                id: speedChoice

                                required property var modelData
                                readonly property bool current: Math.abs(root.player.speed - modelData.rate) < 0.01

                                width: (speedGrid.width - 2 * speedGrid.spacing) / 3
                                implicitHeight: 12 + rate.implicitHeight + 2 + note.implicitHeight + 12
                                hoverEnabled: true
                                focusPolicy: Qt.TabFocus
                                Accessible.name: modelData.rate + "×"
                                Accessible.checkable: true
                                Accessible.checked: current
                                onClicked: root.player.speed = modelData.rate

                                background: Rectangle {
                                    radius: 6
                                    color: speedChoice.current ? Qt.rgba(96 / 255, 205 / 255, 1, 0.18)
                                                               : Qt.rgba(1, 1, 1, speedChoice.hovered ? 0.08 : 0.05)
                                    border.width: PixelAlign.grid.pixels(1)
                                    PixelAlign.enabled: true
                                    border.color: speedChoice.current ? Qt.rgba(96 / 255, 205 / 255, 1, 0.6)
                                                                      : Qt.rgba(1, 1, 1, 0.08)

                                    FocusRing {
                                        controlRadius: 6
                                        visible: speedChoice.visualFocus
                                    }
                                }

                                contentItem: Column {
                                    topPadding: 12
                                    spacing: 2

                                    AppText {
                                        id: rate

                                        width: parent.width
                                        horizontalAlignment: Text.AlignHCenter
                                        text: speedChoice.modelData.rate + "×"
                                        textFormat: Text.PlainText
                                        color: speedChoice.current ? "#ffffff" : Qt.rgba(1, 1, 1, 0.8)
                                        font.family: HaloTheme.monoFamily
                                        font.pixelSize: 15
                                        font.weight: Font.Bold
                                    }

                                    AppText {
                                        id: note

                                        width: parent.width
                                        horizontalAlignment: Text.AlignHCenter
                                        text: speedChoice.modelData.note
                                        textFormat: Text.PlainText
                                        color: Qt.rgba(1, 1, 1, 0.5)
                                        font.family: HaloTheme.sansFamily
                                        font.pixelSize: 12
                                    }
                                }
                            }
                        }
                    }

                    PanelHint {
                        width: parent.width
                        wrapMode: Text.Wrap
                        font.pixelSize: 14
                        color: Qt.rgba(1, 1, 1, 0.5)
                        text: qsTr("Pitch is corrected up to 2×. Beyond that mpv drops the audio filter.")
                    }
                }
            }
        }
    }

    // Small text pieces the panel repeats.
    component PanelKicker: AppText {
        textFormat: Text.PlainText
        color: Qt.rgba(1, 1, 1, 0.5)
        font.family: HaloTheme.monoFamily
        font.pixelSize: 12
        font.weight: Font.Bold
        font.letterSpacing: 1.92
    }

    component PanelHint: AppText {
        textFormat: Text.PlainText
        color: Qt.rgba(1, 1, 1, 0.56)
        font.family: HaloTheme.sansFamily
        font.pixelSize: 14
    }

    component PanelCardTitle: AppText {
        textFormat: Text.PlainText
        color: "#ffffff"
        font.family: HaloTheme.sansFamily
        font.pixelSize: 16
        font.weight: Font.DemiBold
    }

    component PanelTick: AppText {
        textFormat: Text.PlainText
        color: Qt.rgba(1, 1, 1, 0.36)
        font.family: HaloTheme.monoFamily
        font.pixelSize: 12
    }
}
