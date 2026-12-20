pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The Subtitles menu: which track, and on its second page how the text
// looks and when it shows. One row per language however many tracks the
// file has in it (Settings' languages first, the one on next, the rest by
// name); a language's versions open under its row. Past a dozen languages a
// box finds one by name, and typing anywhere in the menu goes into it.
PlayerMenu {
    id: root

    required property PlayerTracks tracks
    required property SettingsModel settings
    /// What the subtitle that is on lets the viewer change (`PlayerPolicy.subtitleControls`).
    required property var controls
    /// `tracks` or `style`.
    property string page: "tracks"
    /// The language row whose versions are open: `file/<name>` or `<addon>/<lang>`.
    property string expandedRow: ""

    readonly property var outlines: [qsTr("None"), qsTr("Thin"), qsTr("Normal"), qsTr("Thick")]
    readonly property var fontFamilies: ["", "Inter", "Source Serif 4", "JetBrains Mono"]
    readonly property var fontLabels: [qsTr("Default"), "Inter", qsTr("Serif"), qsTr("Mono")]

    readonly property int languageCount: {
        let count = tracks.fileSubtitleGroups.length
        for (const addon of tracks.addonSubtitles)
            count += addon.languages.length
        return count
    }
    readonly property bool searchable: languageCount > 12
    readonly property string query: searchable ? search.text.trim().toLowerCase() : ""
    readonly property int hiddenCount: tracks.hiddenFileSubtitles + tracks.hiddenAddonSubtitles

    function matches(text) {
        return root.query.length === 0 || String(text).toLowerCase().indexOf(root.query) >= 0
    }

    /// The file's languages the box lets through, each told whether a line
    /// goes above it (where Settings' languages end and the rest begin).
    readonly property var fileGroups: {
        const shown = tracks.fileSubtitleGroups.filter(group => root.matches(group.name)
            || group.tracks.some(track => root.matches(track.title)))
        return shown.map((group, index) => Object.assign({}, group, {
            divided: index > 0 && shown[index - 1].wanted && !group.wanted
        }))
    }

    readonly property var addonGroups: tracks.addonSubtitles.map(addon => Object.assign({}, addon, {
        languages: addon.languages.filter(language => root.matches(language.label))
    })).filter(addon => addon.languages.length > 0)

    /// Closes what is open inside the menu; false when nothing was.
    function peel() {
        if (root.expandedRow.length > 0) {
            root.expandedRow = ""
            return true
        }
        if (root.page === "style") {
            root.page = "tracks"
            return true
        }
        if (search.text.length > 0) {
            search.text = ""
            return true
        }
        return false
    }

    title: page === "style" ? qsTr("Style and timing") : qsTr("Subtitles")
    canGoBack: page === "style"
    actionText: page === "tracks" ? qsTr("Style and timing") : ""
    onBackRequested: page = "tracks"
    onActionRequested: page = "style"

    typeAhead: root.searchable && root.page === "tracks"

    // Typing finds a language: the first letter goes into the box.
    Keys.onPressed: event => {
        if (!root.searchable || root.page !== "tracks" || search.inputItem.activeFocus)
            return
        if (event.text.length === 1 && event.text.trim().length === 1
                && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier))) {
            search.text += event.text
            search.inputItem.forceActiveFocus()
            event.accepted = true
        }
    }

    // ── Which track ──────────────────────────────────────────────────────
    Column {
        width: parent.width
        visible: root.page === "tracks"

        SearchBox {
            id: search

            width: parent.width
            visible: root.searchable
            placeholderText: qsTr("Find a language")
        }

        Item {
            width: 1
            height: root.searchable ? 6 : 0
        }

        MenuRow {
            width: parent.width
            visible: root.query.length === 0
            title: qsTr("Off")
            active: root.tracks.subtitles.length > 0 && root.tracks.subtitles[0].selected
            onClicked: root.tracks.selectSubtitle(0)
        }

        MenuKicker {
            visible: root.fileGroups.length > 0
            text: qsTr("IN THIS FILE")
        }

        Repeater {
            model: root.fileGroups

            Column {
                id: fileGroup

                required property var modelData

                readonly property string rowKey: "file/" + modelData.name
                readonly property var members: modelData.tracks
                readonly property bool single: members.length === 1
                readonly property var chosen: members.find(track => track.selected)
                readonly property bool open: root.expandedRow === rowKey || root.query.length > 0 && !single

                width: parent.width

                Rectangle {
                    visible: fileGroup.modelData.divided
                    x: 10
                    width: parent.width - 20
                    height: 1
                    color: Qt.rgba(1, 1, 1, 0.1)
                }

                Item {
                    visible: fileGroup.modelData.divided
                    width: 1
                    height: 4
                }

                MenuRow {
                    width: parent.width
                    title: fileGroup.modelData.name.length > 0
                           ? fileGroup.modelData.name
                           : (fileGroup.single ? fileGroup.members[0].title : qsTr("Other tracks"))
                    note: {
                        if (!fileGroup.single)
                            return fileGroup.chosen ? fileGroup.chosen.title : qsTr("%1 versions").arg(fileGroup.members.length)
                        const track = fileGroup.members[0]
                        const parts = []
                        if (fileGroup.modelData.name.length > 0 && track.title !== fileGroup.modelData.name)
                            parts.push(track.title)
                        if (track.note.length > 0)
                            parts.push(track.note)
                        return parts.join(" · ")
                    }
                    badge: fileGroup.single ? fileGroup.members[0].codec : ""
                    active: fileGroup.modelData.selected
                    expandable: !fileGroup.single
                    reserveChevron: true
                    expanded: fileGroup.open
                    // A language of several versions takes its first; its
                    // chevron lists the others.
                    onClicked: root.tracks.selectSubtitle((fileGroup.chosen || fileGroup.members[0]).id)
                    onExpandToggled: root.expandedRow = root.expandedRow === fileGroup.rowKey ? "" : fileGroup.rowKey
                }

                Repeater {
                    model: fileGroup.open ? fileGroup.members : []

                    MenuRow {
                        required property var modelData

                        width: fileGroup.width
                        indent: true
                        title: modelData.title
                        note: modelData.note
                        badge: modelData.codec
                        active: modelData.selected
                        onClicked: root.tracks.selectSubtitle(modelData.id)
                    }
                }
            }
        }

        MenuKicker {
            text: qsTr("FROM ADD-ONS")
        }

        MenuHint {
            visible: root.tracks.addonState === "none"
            text: qsTr("Not available for this video.")
        }

        Row {
            visible: root.tracks.addonState === "searching"
            leftPadding: 10
            spacing: 8
            height: 32

            Spinner {
                anchors.verticalCenter: parent.verticalCenter
                size: 14
            }

            MenuHint {
                anchors.verticalCenter: parent.verticalCenter
                leftPadding: 0
                text: qsTr("Searching add-ons…")
            }
        }

        MenuHint {
            width: parent.width
            visible: root.tracks.addonState === "done" && root.addonGroups.length === 0
            wrapMode: Text.WordWrap
            text: root.query.length > 0 ? qsTr("No add-on subtitles in that language.")
                                        : (root.tracks.hiddenAddonSubtitles > 0
                                           ? qsTr("None in your languages.")
                                           : qsTr("No add-on subtitles found."))
        }

        Repeater {
            model: root.addonGroups

            Column {
                id: addonGroup

                required property var modelData

                width: parent.width

                MenuHint {
                    visible: root.addonGroups.length > 1
                    text: addonGroup.modelData.addonName
                }

                Repeater {
                    model: addonGroup.modelData.languages

                    Column {
                        id: languageRow

                        required property var modelData

                        readonly property string rowKey: addonGroup.modelData.addonId + "/" + modelData.lang
                        readonly property var variants: modelData.variants
                        readonly property int activeIndex: variants.findIndex(variant => variant.selected)
                        readonly property bool open: root.expandedRow === rowKey

                        width: addonGroup.width

                        MenuRow {
                            width: parent.width
                            title: languageRow.modelData.label
                            note: {
                                if (languageRow.variants.length < 2)
                                    return root.addonGroups.length > 1 ? "" : addonGroup.modelData.addonName
                                return languageRow.activeIndex >= 0
                                    ? qsTr("Version %1 of %2").arg(languageRow.activeIndex + 1).arg(languageRow.variants.length)
                                    : qsTr("%1 versions").arg(languageRow.variants.length)
                            }
                            badge: root.tracks.hashMatched ? qsTr("EXACT MATCH") : ""
                            badgeGood: true
                            active: languageRow.activeIndex >= 0
                            expandable: languageRow.variants.length > 1
                            reserveChevron: true
                            expanded: languageRow.open
                            // The row takes the add-on's own best pick.
                            onClicked: root.tracks.selectSubtitle(languageRow.variants[Math.max(0, languageRow.activeIndex)].id)
                            onExpandToggled: root.expandedRow = languageRow.open ? "" : languageRow.rowKey
                        }

                        Repeater {
                            model: languageRow.open ? languageRow.variants : []

                            MenuRow {
                                required property var modelData
                                required property int index

                                width: languageRow.width
                                indent: true
                                title: qsTr("Version %1").arg(index + 1)
                                note: modelData.key
                                active: modelData.selected
                                onClicked: root.tracks.selectSubtitle(modelData.id)
                            }
                        }
                    }
                }
            }
        }

        // Found by the video's name rather than its exact file: a quiet
        // note, as the timing is usually right.
        MenuHint {
            width: parent.width
            visible: root.tracks.addonState === "done" && !root.tracks.hashMatched && root.addonGroups.length > 0
            wrapMode: Text.WordWrap
            text: qsTr("Matched by name, so timing may be slightly off.")
        }

        // Settings lists only some languages: the rest can be shown for
        // this video without changing that.
        T.AbstractButton {
            id: showAll

            width: parent.width
            visible: root.hiddenCount > 0 && !root.tracks.showingAllLanguages
            height: visible ? 40 : 0
            hoverEnabled: true
            focusPolicy: Qt.TabFocus
            Accessible.name: showAllLabel.text
            onClicked: root.tracks.showAllSubtitleLanguages()

            background: Rectangle {
                radius: 8
                color: showAll.hovered ? Qt.rgba(1, 1, 1, 0.07) : "transparent"

                FocusRing {
                    controlRadius: 8
                    visible: showAll.visualFocus
                }
            }

            contentItem: AppText {
                id: showAllLabel

                leftPadding: 10
                verticalAlignment: Text.AlignVCenter
                text: qsTr("Show all languages · %1 hidden by Settings").arg(root.hiddenCount)
                textFormat: Text.PlainText
                color: "#60cdff"
                font.family: HaloTheme.sansFamily
                font.pixelSize: 13
                font.weight: Font.DemiBold
                PixelAlign.enabled: true
                PixelAlign.baseline: true
            }
        }
    }

    // ── How it looks, and when it shows ──────────────────────────────────
    Column {
        width: parent.width
        visible: root.page === "style"
        leftPadding: 10
        rightPadding: 10
        bottomPadding: 6
        spacing: 14

        Item {
            width: parent.width - 20
            height: sizeTitle.implicitHeight

            MenuLabel {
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
                font.pixelSize: 13
                font.weight: Font.DemiBold
            }
        }

        Slider {
            width: parent.width - 20
            from: 50
            to: 200
            stepSize: 5
            snapMode: T.Slider.SnapAlways
            value: root.settings.subtitleScale
            Accessible.name: qsTr("Subtitle size")
            onMoved: root.settings.setSubtitleScale(Math.round(value))
        }

        MenuHint {
            width: parent.width - 20
            visible: root.controls.bitmap === true
            leftPadding: 0
            wrapMode: Text.WordWrap
            text: qsTr("This track is a picture: it can be resized but not restyled.")
        }

        PanelStepper {
            width: parent.width - 20
            title: qsTr("Delay")
            note: qsTr("Shifts the subtitles against the picture")
            value: root.tracks.subtitleDelay
            onChangeRequested: seconds => root.tracks.setSubtitleDelay(seconds)
        }

        Column {
            width: parent.width - 20
            spacing: 8

            MenuLabel {
                text: qsTr("Outline")
            }

            PanelTray {
                width: parent.width
                enabled: root.controls.looks
                fontSize: 13
                labels: root.outlines
                currentIndex: root.settings.subtitleOutline
                onActivated: index => root.settings.setSubtitleOutline(index)
            }
        }

        Item {
            width: parent.width - 20
            height: shadowToggle.implicitHeight

            MenuLabel {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Shadow")
            }

            Toggle {
                id: shadowToggle

                anchors.right: parent.right
                enabled: root.controls.looks
                checked: root.settings.subtitleShadow
                Accessible.name: qsTr("Subtitle shadow")
                onToggled: root.settings.setSubtitleShadow(checked)
            }
        }

        Column {
            width: parent.width - 20
            spacing: 8

            MenuLabel {
                text: qsTr("Font")
            }

            PanelTray {
                width: parent.width
                enabled: root.controls.looks
                fontSize: 13
                labels: root.fontLabels
                currentIndex: Math.max(0, root.fontFamilies.indexOf(root.settings.subtitleFont))
                onActivated: index => root.settings.setSubtitleFont(root.fontFamilies[index])
            }
        }

        Item {
            width: parent.width - 20
            height: Math.max(stylingToggle.implicitHeight, stylingText.implicitHeight)

            Column {
                id: stylingText

                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - stylingToggle.width - 12
                spacing: 2

                MenuLabel {
                    width: parent.width
                    text: qsTr("Keep the track's own style")
                }

                MenuHint {
                    width: parent.width
                    leftPadding: 0
                    visible: text.length > 0
                    wrapMode: Text.WordWrap
                    text: root.controls.note || ""
                }
            }

            Toggle {
                id: stylingToggle

                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                enabled: root.controls.trackStyling
                checked: root.settings.subtitleTrackStyling
                Accessible.name: qsTr("Keep a styled track's own look")
                onToggled: root.settings.setSubtitleTrackStyling(checked)
            }
        }
    }
}
