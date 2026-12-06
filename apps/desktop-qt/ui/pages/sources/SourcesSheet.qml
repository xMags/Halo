pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The sources sheet (`SourcesSheet.tsx`, `SourceCards.tsx`, sources.css): a
// 640 px panel sliding in from the right over a scrim, listing every source
// the add-ons offer for one video, ranked for this device. The header names
// the video; below it the saved copy, a banner when add-ons did not answer,
// the quality pills and the sort, then the best pick in its own block with
// Play and Save, and the rest grouped by provider. Under Recommended the
// sources that must download first wait behind one row.
Item {
    id: root

    required property SourcesModel model
    required property Navigator navigator
    required property DownloadsModel downloads

    signal sourceChosen(var source, var subject)
    signal saveRequested(var source, var subject)
    signal copyRequested(string text)
    signal playSavedRequested(string jobId)

    readonly property bool shown: navigator.sheetOpen
    readonly property var subject: model.subject
    readonly property var listing: model.listing
    readonly property bool poolEmpty: (model.filterCounts[0] || 0) === 0
    readonly property bool nothingAnswered: model.answeredAddons === 0 && model.failedAddons > 0
    // A copy already on this device: it plays without the network. Read again
    // whenever the list of downloads or what is running changes.
    readonly property var savedCopy: {
        const rows = downloads.count + downloads.active
        return rows >= 0 ? downloads.copyOf(subject.videoId || "") : ({})
    }
    readonly property bool hasCopy: Object.keys(savedCopy).length > 0
    property string expandedKey: ""
    property bool pickExpanded: false
    /// What had the keyboard before the sheet took it, to hand it back.
    property Item focusBefore: null

    /// How far the panel is out: 0 closed, 1 open. The slide animates this,
    /// not the panel's position, so a window resize moves the panel at once
    /// instead of sliding a closed panel across the newly uncovered edge.
    property real reveal: shown ? 1 : 0

    Behavior on reveal {
        NumberAnimation {
            duration: 240
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.215, 0.61, 0.355, 1, 1, 1]
        }
    }

    visible: shown || reveal > 0
    enabled: shown

    onShownChanged: {
        if (shown) {
            expandedKey = ""
            pickExpanded = false
            model.load(navigator.sheet)
            // The keyboard comes to the sheet, so Escape closes it and Tab
            // starts among its own controls.
            focusBefore = Window.activeFocusItem
            forceActiveFocus(Qt.OtherFocusReason)
        } else {
            model.clear()
            if (focusBefore && focusBefore.visible)
                focusBefore.forceActiveFocus(Qt.OtherFocusReason)
            focusBefore = null
        }
    }

    Keys.onEscapePressed: navigator.closeSheet()
    // Tab stays among the sheet's own controls: the page under it is hidden
    // from the eye, so it must be from the keyboard too, or Enter there would
    // act on something nobody can see.
    Keys.onTabPressed: event => {
        moveFocus(true)
        event.accepted = true
    }
    Keys.onBacktabPressed: event => {
        moveFocus(false)
        event.accepted = true
    }

    function holds(item) {
        for (let up = item.parent; up; up = up.parent) {
            if (up === root)
                return true
        }
        return false
    }

    /// The next control of the sheet's along the focus chain, wrapping
    /// round past everything outside it.
    function moveFocus(forward) {
        const start = Window.activeFocusItem
        let item = start
        // Bounded: the chain is finite, but never trust it to come back.
        for (let step = 0; item && step < 2000; ++step) {
            item = item.nextItemInFocusChain(forward)
            if (!item || item === start)
                return
            if (holds(item) && item.visible && item.enabled) {
                item.forceActiveFocus(forward ? Qt.TabFocusReason : Qt.BacktabFocusReason)
                return
            }
        }
    }

    function play(source) {
        root.sourceChosen(source, root.subject)
    }

    // The scrim: a click outside closes the sheet.
    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(0, 0, 0, 0.4)
        opacity: root.shown ? 1 : 0

        Behavior on opacity {
            NumberAnimation {
                duration: 240
            }
        }

        TapHandler {
            onTapped: root.navigator.closeSheet()
        }
    }

    // ── Shared pieces ──

    // Status: instant green, caching amber, a wait grey.
    component StatusLine: Row {
        property string kind: "cold"
        property string label: ""

        spacing: 8

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 6
            height: 6
            radius: 3
            color: parent.kind === "instant" ? HaloTheme.palette.success
                   : (parent.kind === "caching" ? HaloTheme.palette.caution : HaloTheme.palette.textQuaternary)
        }

        AppText {
            anchors.verticalCenter: parent.verticalCenter
            text: parent.label
            color: parent.kind === "instant" ? HaloTheme.palette.success
                   : (parent.kind === "caching" ? HaloTheme.palette.caution : HaloTheme.palette.textTertiary)
            font.family: HaloTheme.sansFamily
            font.pixelSize: 14
            textFormat: Text.PlainText
        }
    }

    component MetaLine: AppText {
        color: HaloTheme.palette.textTertiary
        font.family: HaloTheme.monoFamily
        font.pixelSize: 12
        font.letterSpacing: 0.24
        elide: Text.ElideRight
        textFormat: Text.PlainText
    }

    component Chevron: T.AbstractButton {
        id: chevron

        property bool expanded: false

        width: 36
        height: 36
        focusPolicy: Qt.TabFocus
        Accessible.name: expanded ? qsTr("Hide source details") : qsTr("Show source details")

        background: Rectangle {
            radius: 4
            color: chevron.hovered ? HaloTheme.palette.subtleHover : "transparent"

            FocusRing {
                visible: chevron.visualFocus
            }
        }

        contentItem: Item {
            Icon {
                anchors.centerIn: parent
                name: chevron.expanded ? "chevronUp" : "chevronDown"
                size: 14
                color: chevron.hovered ? HaloTheme.palette.textPrimary : HaloTheme.palette.textTertiary
            }
        }
    }

    // The sheet's buttons: 4 px corners, 44 for the pick, 34 in details.
    component SheetButton: T.AbstractButton {
        id: sheetButton

        property bool accent: false
        property bool solid: false
        property string iconName: ""
        property real controlHeight: 44

        implicitHeight: controlHeight
        implicitWidth: buttonRow.implicitWidth + 32
        focusPolicy: Qt.TabFocus
        Accessible.name: text

        background: Rectangle {
            radius: sheetButton.controlHeight >= 44 ? 6 : 4
            color: sheetButton.accent ? HaloTheme.palette.accentFill
                   : (sheetButton.solid ? HaloTheme.palette.textPrimary
                      : (sheetButton.hovered ? HaloTheme.palette.controlHover : HaloTheme.palette.controlFill))
            border.width: PixelAlign.pixels(sheetButton.accent || sheetButton.solid ? 0 : 1)
            PixelAlign.enabled: true
            border.color: HaloTheme.palette.controlStroke

            FocusRing {
                controlRadius: parent.radius
                visible: sheetButton.visualFocus
            }
        }

        contentItem: Item {
            Row {
                id: buttonRow

                anchors.centerIn: parent
                spacing: 8

                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: sheetButton.iconName.length > 0
                    name: sheetButton.iconName.length > 0 ? sheetButton.iconName : "play"
                    size: 15
                    color: sheetButton.accent ? HaloTheme.palette.onAccent
                           : (sheetButton.solid ? HaloTheme.palette.window : HaloTheme.palette.textPrimary)
                }

                AppText {
                    anchors.verticalCenter: parent.verticalCenter
                    text: sheetButton.text
                    color: sheetButton.accent ? HaloTheme.palette.onAccent
                           : (sheetButton.solid ? HaloTheme.palette.window : HaloTheme.palette.textPrimary)
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: sheetButton.controlHeight >= 44 ? 15 : 14
                    font.weight: sheetButton.controlHeight >= 44 ? Font.DemiBold : Font.Normal
                    textFormat: Text.PlainText
                }
            }
        }
    }

    // What the release says about itself and what it asks of the line:
    // the file, a warning, the facts two to a row, then the actions.
    component DetailsPanel: Column {
        id: details

        required property var source

        readonly property var facts: source.details || ({})

        spacing: 12

        AppText {
            width: parent.width
            wrapMode: Text.WrapAnywhere
            maximumLineCount: 2
            elide: Text.ElideRight
            text: details.source.file || ""
            color: HaloTheme.palette.textTertiary
            font.family: HaloTheme.monoFamily
            font.pixelSize: 12
            lineHeightMode: Text.FixedHeight
            lineHeight: 18
            textFormat: Text.PlainText
        }

        Row {
            visible: (details.source.warning || "").length > 0
            spacing: 7

            Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: "warning"
                size: 14
                color: HaloTheme.palette.caution
            }

            AppText {
                anchors.verticalCenter: parent.verticalCenter
                text: details.source.warning || ""
                color: HaloTheme.palette.caution
                font.family: HaloTheme.sansFamily
                font.pixelSize: 13
                textFormat: Text.PlainText
            }
        }

        // The facts, split by hairlines on the divider colour.
        Rectangle {
            width: parent.width
            height: factGrid.height + 2
            radius: 8
            color: HaloTheme.palette.divider

            Grid {
                id: factGrid

                readonly property var cells: {
                    const cells = (details.facts.rows || []).map(row => ({ label: row.label, value: row.value, wide: false }))
                    cells.push({ label: qsTr("From"), value: details.source.provider
                                 + ((details.facts.cacheLabel || "").length > 0 ? "  ·  " + details.facts.cacheLabel : ""), wide: false })
                    return cells
                }

                x: 1
                y: 1
                width: parent.width - 2
                columns: 2
                columnSpacing: 1
                rowSpacing: 1

                Repeater {
                    model: factGrid.cells

                    Rectangle {
                        id: factCell

                        required property var modelData

                        width: (factGrid.width - 1) / 2
                        height: 58
                        color: HaloTheme.palette.window

                        Column {
                            x: 12
                            y: 10
                            width: parent.width - 24
                            spacing: 4

                            AppText {
                                text: factCell.modelData.label.toUpperCase()
                                color: HaloTheme.palette.textQuaternary
                                font.family: HaloTheme.monoFamily
                                font.pixelSize: 11
                                font.letterSpacing: 1.1
                                textFormat: Text.PlainText
                            }

                            AppText {
                                width: parent.width
                                elide: Text.ElideRight
                                text: factCell.modelData.value
                                color: HaloTheme.palette.textPrimary
                                font.family: HaloTheme.sansFamily
                                font.pixelSize: 14
                                font.weight: Font.Medium
                                textFormat: Text.PlainText
                            }
                        }
                    }
                }
            }
        }

        // Bandwidth against the measured line.
        Column {
            visible: (details.facts.bandwidth || "").length > 0
            width: parent.width
            spacing: 6

            Item {
                width: parent.width
                height: 18

                AppText {
                    text: details.facts.bandwidth || ""
                    color: HaloTheme.palette.textPrimary
                    font.family: HaloTheme.monoFamily
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    textFormat: Text.PlainText
                }

                AppText {
                    anchors.right: parent.right
                    text: details.facts.bandwidthNote || ""
                    color: HaloTheme.palette.textTertiary
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 12
                    textFormat: Text.PlainText
                }
            }

            Rectangle {
                width: parent.width
                height: 4
                radius: 2
                color: HaloTheme.palette.controlStrongStroke

                Rectangle {
                    width: parent.width * Math.min(1, details.facts.bandwidthFraction || 0)
                    height: parent.height
                    radius: 2
                    color: (details.source.warning || "").length > 0 ? HaloTheme.palette.caution : HaloTheme.palette.accent
                }
            }
        }

        Row {
            spacing: 8

            SheetButton {
                controlHeight: 34
                iconName: "downloads"
                text: root.hasCopy ? qsTr("Save instead") : qsTr("Save for offline")
                onClicked: root.saveRequested(details.source, root.subject)
            }

            // Copying is the quiet action: no fill until hovered.
            T.AbstractButton {
                id: copyButton

                height: 34
                width: copyText.implicitWidth + 24
                focusPolicy: Qt.TabFocus
                Accessible.name: qsTr("Copy file name")
                onClicked: root.copyRequested(details.source.file)

                background: Rectangle {
                    radius: 4
                    color: copyButton.hovered ? HaloTheme.palette.controlFill : "transparent"
                }

                contentItem: AppText {
                    id: copyText

                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    text: qsTr("Copy file name")
                    color: copyButton.hovered ? HaloTheme.palette.textPrimary : HaloTheme.palette.textSecondary
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 14
                    textFormat: Text.PlainText
                }
            }
        }
    }

    // ── The panel ──

    Rectangle {
        id: panel

        y: 0
        x: root.width - width * root.reveal
        width: Math.min(640, root.width)
        height: root.height
        color: HaloTheme.palette.window

        Rectangle {
            width: PixelAlign.hairline
            PixelAlign.enabled: true
            height: parent.height
            color: HaloTheme.palette.divider
        }

        // Swallows clicks so the scrim does not see them.
        TapHandler {}

        // The header: the title, one count line, and the close button.
        Item {
            id: head

            width: parent.width
            height: headText.height + 24 + 16

            Column {
                id: headText

                x: 32
                y: 24
                width: parent.width - 32 - 32 - 32 - 16

                AppText {
                    width: parent.width
                    bottomPadding: 4
                    visible: text.length > 0
                    elide: Text.ElideRight
                    text: [Format.episodeLabel(root.subject.episodeLabel || ""), root.subject.showName !== root.subject.title ? (root.subject.showName || "") : ""]
                          .filter(part => part.length > 0).join("  ·  ")
                    color: HaloTheme.palette.textTertiary
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 13
                    font.letterSpacing: 0.78
                    textFormat: Text.PlainText
                }

                AppText {
                    width: parent.width
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    text: root.subject.title || qsTr("Choose a source")
                    color: HaloTheme.palette.textPrimary
                    font.family: HaloTheme.displayFamily
                    font.pixelSize: 24
                    font.weight: Font.DemiBold
                    font.letterSpacing: -0.24
                    lineHeightMode: Text.FixedHeight
                    lineHeight: 29
                    textFormat: Text.PlainText
                }

                AppText {
                    width: parent.width
                    topPadding: 5
                    elide: Text.ElideRight
                    text: root.model.summary
                    color: HaloTheme.palette.textTertiary
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 14
                    textFormat: Text.PlainText
                }
            }

            T.AbstractButton {
                id: closeButton

                x: parent.width - 32 - width
                y: 24
                width: 32
                height: 32
                Accessible.name: qsTr("Close sources")
                onClicked: root.navigator.closeSheet()

                background: Rectangle {
                    radius: 4
                    color: closeButton.hovered ? HaloTheme.palette.controlHover : "transparent"
                }

                contentItem: Item {
                    Icon {
                        anchors.centerIn: parent
                        name: "close"
                        size: 12
                        color: HaloTheme.palette.textSecondary
                    }
                }
            }
        }

        // Everything below the header scrolls as one column.
        SmoothWheel {
            flickable: scroller
        }

        Flickable {
            id: scroller

            anchors.top: head.bottom
            anchors.bottom: parent.bottom
            width: parent.width
            contentWidth: width
            contentHeight: list.height
            boundsBehavior: Flickable.StopAtBounds
            clip: true

            Column {
                id: list

                x: 32
                y: 2
                width: scroller.width - 32 - 24
                bottomPadding: 26

                // The copy saved on this device.
                Rectangle {
                    visible: root.hasCopy
                    width: parent.width
                    height: visible ? offlineColumn.height + 36 : 0
                    radius: 10
                    color: HaloTheme.palette.cardFill
                    border.width: PixelAlign.pixels(1)
                    PixelAlign.enabled: true
                    border.color: HaloTheme.palette.infoStroke

                    Column {
                        id: offlineColumn

                        x: 18
                        y: 18
                        width: parent.width - 36

                        Row {
                            spacing: 8

                            StatusLine {
                                anchors.verticalCenter: parent.verticalCenter
                                kind: "instant"
                                label: qsTr("Saved on this device")
                            }

                            AppText {
                                anchors.verticalCenter: parent.verticalCenter
                                text: "·  " + qsTr("Plays offline")
                                color: HaloTheme.palette.textTertiary
                                font.family: HaloTheme.sansFamily
                                font.pixelSize: 14
                                textFormat: Text.PlainText
                            }
                        }

                        Row {
                            topPadding: 14
                            spacing: 14

                            QualityMedal {
                                anchors.verticalCenter: parent.verticalCenter
                                plate: root.savedCopy.plate || ""
                                tag: root.savedCopy.tag || ""
                                finish: root.savedCopy.finish || "plain"
                                size: QualityMedal.Size.Large
                            }

                            MetaLine {
                                anchors.verticalCenter: parent.verticalCenter
                                text: root.savedCopy.meta || ""
                            }
                        }

                        Item {
                            width: 1
                            height: 16
                        }

                        SheetButton {
                            width: parent.width
                            solid: true
                            iconName: "playSolid"
                            text: qsTr("Play offline")
                            onClicked: root.playSavedRequested(root.savedCopy.jobId)
                        }
                    }
                }

                Item {
                    visible: root.hasCopy
                    width: 1
                    height: 14
                }

                // Some or all add-ons did not answer.
                InfoBar {
                    visible: !root.model.loading && root.model.failedAddons > 0
                    width: parent.width
                    title: root.nothingAnswered
                        ? qsTr("Nothing could be reached")
                        : (root.model.failedAddons === 1 ? qsTr("1 add-on did not answer")
                                                         : qsTr("%1 add-ons did not answer").arg(root.model.failedAddons))
                    message: root.nothingAnswered
                        ? qsTr("Halo could not reach any add-on. A copy saved on this device still plays without a connection.")
                        : qsTr("Showing what the other %1 returned. Some sources may be missing.").arg(
                              root.model.answeredAddons === 1 ? qsTr("add-on") : qsTr("%1 add-ons").arg(root.model.answeredAddons))

                    Button {
                        text: qsTr("Ask them again")
                        onClicked: root.model.retry()
                    }
                }

                Item {
                    visible: !root.model.loading && root.model.failedAddons > 0
                    width: 1
                    height: 14
                }

                // The quality pills, and the sort behind its glyph.
                Item {
                    visible: !root.model.loading && !root.poolEmpty
                    width: parent.width
                    height: visible ? 36 + 14 : 0

                    Row {
                        spacing: 4

                        Repeater {
                            model: [qsTr("All"), qsTr("4K"), qsTr("1080p"), qsTr("720p")]

                            T.AbstractButton {
                                id: pill

                                required property string modelData
                                required property int index
                                readonly property bool on: root.model.filter === index

                                height: 32
                                width: pillRow.implicitWidth + 24
                                focusPolicy: Qt.TabFocus
                                Accessible.role: Accessible.RadioButton
                                Accessible.name: modelData
                                Accessible.checked: on
                                onClicked: root.model.filter = index

                                background: Rectangle {
                                    radius: 4
                                    color: pill.on ? HaloTheme.palette.accentTint
                                                   : (pill.hovered ? HaloTheme.palette.subtleHover : "transparent")
                                    border.width: PixelAlign.pixels(pill.on ? 1 : 0)
                                    PixelAlign.enabled: true
                                    border.color: HaloTheme.palette.infoStroke

                                    FocusRing {
                                        visible: pill.visualFocus
                                    }
                                }

                                contentItem: Item {
                                    Row {
                                        id: pillRow

                                        anchors.centerIn: parent
                                        spacing: 7

                                        AppText {
                                            anchors.verticalCenter: parent.verticalCenter
                                            text: pill.modelData
                                            color: pill.on ? HaloTheme.palette.accent : HaloTheme.palette.textTertiary
                                            font.family: HaloTheme.sansFamily
                                            font.pixelSize: 14
                                            textFormat: Text.PlainText
                                        }

                                        AppText {
                                            anchors.verticalCenter: parent.verticalCenter
                                            text: String(root.model.filterCounts[pill.index] || 0)
                                            color: HaloTheme.palette.textQuaternary
                                            font.family: HaloTheme.sansFamily
                                            font.pixelSize: 12
                                            textFormat: Text.PlainText
                                        }
                                    }
                                }
                            }
                        }
                    }

                    T.AbstractButton {
                        id: sortButton

                        anchors.right: parent.right
                        width: 36
                        height: 36
                        Accessible.name: qsTr("Sort: %1").arg(root.model.sortNames[root.model.sort] || "")
                        onClicked: sortMenu.open()

                        background: Rectangle {
                            radius: 4
                            color: sortButton.hovered ? HaloTheme.palette.subtleHover : "transparent"
                        }

                        contentItem: Item {
                            Icon {
                                anchors.centerIn: parent
                                name: "sort"
                                size: 16
                                color: HaloTheme.palette.textSecondary
                            }
                        }

                        Menu {
                            id: sortMenu

                            y: sortButton.height + 4

                            Repeater {
                                model: root.model.sortNames

                                MenuItem {
                                    required property string modelData
                                    required property int index

                                    text: modelData
                                    checkable: true
                                    radio: true
                                    checked: root.model.sort === index
                                    onClicked: {
                                        root.model.sort = index
                                        sortMenu.close()
                                    }
                                }
                            }
                        }
                    }
                }

                // While the add-ons are asked: cards shaped like the real ones.
                Column {
                    visible: root.model.loading
                    width: parent.width
                    topPadding: 4
                    spacing: 6

                    AppText {
                        bottomPadding: 12
                        text: qsTr("Asking your add-ons…")
                        color: HaloTheme.palette.textTertiary
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 14
                        textFormat: Text.PlainText
                    }

                    Repeater {
                        model: 3

                        Rectangle {
                            width: list.width
                            height: 72
                            radius: 10
                            color: HaloTheme.palette.cardFill
                            border.width: PixelAlign.pixels(1)
                            PixelAlign.enabled: true
                            border.color: HaloTheme.palette.cardStroke

                            Rectangle {
                                x: 14
                                anchors.verticalCenter: parent.verticalCenter
                                width: 96
                                height: 24
                                radius: 4
                                color: HaloTheme.palette.subtleHover
                            }

                            Column {
                                x: 14 + 96 + 14
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 8

                                Rectangle {
                                    width: 140
                                    height: 10
                                    radius: 4
                                    color: HaloTheme.palette.subtleHover
                                }

                                Rectangle {
                                    width: 220
                                    height: 8
                                    radius: 4
                                    color: HaloTheme.palette.subtleHover
                                }
                            }

                            SequentialAnimation on opacity {
                                running: root.model.loading
                                loops: Animation.Infinite
                                NumberAnimation { from: 1; to: 0.55; duration: 1300 }
                                NumberAnimation { from: 0.55; to: 1; duration: 1300 }
                            }
                        }
                    }
                }

                // Nothing to list: nobody answered, nobody had a file, or the
                // filter hides them all.
                Column {
                    visible: !root.model.loading && root.model.entries.length === 0
                             && root.subject.title !== undefined && !root.nothingAnswered
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.min(380, parent.width)
                    topPadding: 24
                    bottomPadding: 40

                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 44
                        height: 44
                        radius: 22
                        color: HaloTheme.palette.cardFill
                        border.width: PixelAlign.pixels(1)
                        PixelAlign.enabled: true
                        border.color: HaloTheme.palette.cardStroke

                        Icon {
                            anchors.centerIn: parent
                            name: root.poolEmpty ? "search" : "filter"
                            size: 18
                            color: HaloTheme.palette.textTertiary
                        }
                    }

                    AppText {
                        width: parent.width
                        topPadding: 16
                        horizontalAlignment: Text.AlignHCenter
                        text: root.poolEmpty ? qsTr("Nothing playable came back") : qsTr("No source matches that filter")
                        color: HaloTheme.palette.textPrimary
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 18
                        font.weight: Font.DemiBold
                        textFormat: Text.PlainText
                    }

                    AppText {
                        width: parent.width
                        topPadding: 7
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        text: root.poolEmpty
                            ? qsTr("Every add-on answered, and none of them had a file for this. This usually clears up within a day of release.")
                            : qsTr("Try All, or widen the quality you are willing to accept.")
                        color: HaloTheme.palette.textSecondary
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 15
                        textFormat: Text.PlainText
                    }

                    Item {
                        width: 1
                        height: 20
                    }

                    Button {
                        anchors.horizontalCenter: parent.horizontalCenter
                        visible: root.poolEmpty
                        text: qsTr("Try again")
                        onClicked: root.model.retry()
                    }
                }

                // The best pick, in its own block with Play and Save.
                Rectangle {
                    id: pickCard

                    readonly property var pick: root.listing.pick || ({})
                    readonly property bool present: Object.keys(pick).length > 0

                    visible: present && !root.model.loading
                    width: parent.width
                    height: visible ? pickColumn.height + 36 : 0
                    radius: 10
                    clip: true
                    border.width: PixelAlign.pixels(1)
                    PixelAlign.enabled: true
                    border.color: HaloTheme.palette.infoStroke
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: Qt.tint(pickCard.HaloTheme.palette.cardFill, pickCard.HaloTheme.palette.accentTint) }
                        GradientStop { position: 0.62; color: pickCard.HaloTheme.palette.cardFill }
                    }

                    Column {
                        id: pickColumn

                        x: 18
                        y: 18
                        width: parent.width - 36

                        Item {
                            width: parent.width
                            height: 20

                            Row {
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 8

                                StatusLine {
                                    anchors.verticalCenter: parent.verticalCenter
                                    kind: pickCard.pick.statusKind || "cold"
                                    label: pickCard.pick.status || ""
                                }

                                AppText {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "·  " + qsTr("Best pick")
                                    color: HaloTheme.palette.textTertiary
                                    font.family: HaloTheme.sansFamily
                                    font.pixelSize: 14
                                    textFormat: Text.PlainText
                                }
                            }

                            Chevron {
                                anchors.right: parent.right
                                anchors.rightMargin: -8
                                anchors.verticalCenter: parent.verticalCenter
                                expanded: root.pickExpanded
                                onClicked: root.pickExpanded = !root.pickExpanded
                            }
                        }

                        Row {
                            topPadding: 14
                            spacing: 14

                            QualityMedal {
                                anchors.verticalCenter: parent.verticalCenter
                                plate: pickCard.pick.plate || ""
                                tag: pickCard.pick.tag || ""
                                finish: pickCard.pick.finish || "plain"
                                size: QualityMedal.Size.Large
                            }

                            MetaLine {
                                anchors.verticalCenter: parent.verticalCenter
                                text: pickCard.pick.meta || ""
                            }
                        }

                        MetaLine {
                            width: parent.width
                            topPadding: 10
                            color: HaloTheme.palette.textQuaternary
                            text: pickCard.pick.file || ""
                        }

                        Row {
                            topPadding: 16
                            width: parent.width
                            spacing: 8

                            // Play leads, Save takes the rest: about five to four.
                            SheetButton {
                                width: (parent.width - 8) * 5 / 9
                                accent: true
                                iconName: "playSolid"
                                text: qsTr("Play")
                                onClicked: root.play(pickCard.pick)
                            }

                            SheetButton {
                                width: (parent.width - 8) * 4 / 9
                                iconName: "downloads"
                                text: root.hasCopy ? qsTr("Save instead") : qsTr("Save for offline")
                                onClicked: root.saveRequested(pickCard.pick, root.subject)
                            }
                        }

                        Item {
                            visible: root.pickExpanded
                            width: parent.width
                            height: visible ? pickDetails.height + 18 + 18 : 0

                            Rectangle {
                                x: -18
                                y: 18
                                width: parent.width + 36
                                height: pickDetails.height + 36
                                color: HaloTheme.palette.subtleHover

                                Rectangle {
                                    width: parent.width
                                    height: PixelAlign.hairline
                                    PixelAlign.enabled: true
                                    color: HaloTheme.palette.divider
                                }
                            }

                            DetailsPanel {
                                id: pickDetails

                                y: 36
                                width: parent.width
                                source: pickCard.pick
                            }
                        }
                    }
                }

                // The rest, grouped by provider.
                Repeater {
                    model: root.model.loading ? [] : (root.listing.items || [])

                    Loader {
                        id: item

                        required property var modelData

                        width: list.width
                        sourceComponent: modelData.kind === "header" ? groupHeader
                                         : (modelData.kind === "more" ? revealRow : sourceCard)

                        Component {
                            id: groupHeader

                            Item {
                                height: 26 + 20 + 10

                                AppText {
                                    y: 26
                                    width: parent.width - 40
                                    elide: Text.ElideRight
                                    text: item.modelData.name
                                    color: HaloTheme.palette.textPrimary
                                    font.family: HaloTheme.sansFamily
                                    font.pixelSize: 16
                                    font.weight: Font.DemiBold
                                    textFormat: Text.PlainText
                                }

                                AppText {
                                    anchors.right: parent.right
                                    y: 28
                                    text: String(item.modelData.count)
                                    color: HaloTheme.palette.textQuaternary
                                    font.family: HaloTheme.sansFamily
                                    font.pixelSize: 13
                                    textFormat: Text.PlainText
                                }
                            }
                        }

                        Component {
                            id: revealRow

                            T.AbstractButton {
                                id: reveal

                                height: 42
                                Accessible.name: item.modelData.label
                                onClicked: root.model.revealCold()

                                background: Item {
                                    Rectangle {
                                        anchors.fill: parent
                                        anchors.topMargin: 2
                                        radius: 10
                                        color: reveal.hovered ? HaloTheme.palette.controlHover : "transparent"
                                    }

                                    // A dashed outline.
                                    Shape {
                                        anchors.fill: parent
                                        anchors.topMargin: 2
                                        preferredRendererType: Shape.CurveRenderer

                                        ShapePath {
                                            strokeColor: HaloTheme.palette.cardStroke
                                            strokeWidth: 1
                                            strokeStyle: ShapePath.DashLine
                                            dashPattern: [6, 5]
                                            fillColor: "transparent"
                                            PathRectangle {
                                                x: 0.5
                                                y: 0.5
                                                width: reveal.width - 1
                                                height: reveal.height - 3
                                                radius: 10
                                            }
                                        }
                                    }
                                }

                                contentItem: AppText {
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    topPadding: 2
                                    text: item.modelData.label
                                    color: HaloTheme.palette.textTertiary
                                    font.family: HaloTheme.sansFamily
                                    font.pixelSize: 14
                                    textFormat: Text.PlainText
                                }
                            }
                        }

                        Component {
                            id: sourceCard

                            Item {
                                id: rowItem

                                readonly property bool expanded: root.expandedKey === (item.modelData.url || "")

                                height: card.height + 6

                                Rectangle {
                                    id: card

                                    width: parent.width
                                    height: cardColumn.height + 2
                                    radius: 10
                                    clip: true
                                    color: HaloTheme.palette.cardFill
                                    border.width: PixelAlign.pixels(1)
                                    PixelAlign.enabled: true
                                    border.color: HaloTheme.palette.cardStroke

                                    Column {
                                        id: cardColumn

                                        x: 1
                                        y: 1
                                        width: parent.width - 2

                                        Item {
                                            width: parent.width
                                            height: Math.max(60, cardText.height + 24)

                                            T.AbstractButton {
                                                id: cardMain

                                                width: parent.width - 36 - 6
                                                height: parent.height
                                                focusPolicy: Qt.TabFocus
                                                Accessible.name: qsTr("Play")
                                                onClicked: root.play(item.modelData)

                                                background: Rectangle {
                                                    color: cardMain.hovered ? HaloTheme.palette.subtlePressed : "transparent"
                                                }

                                                contentItem: Item {
                                                    QualityMedal {
                                                        id: medal

                                                        x: 14
                                                        anchors.verticalCenter: parent.verticalCenter
                                                        plate: item.modelData.plate || ""
                                                        tag: item.modelData.tag || ""
                                                        finish: item.modelData.finish || "plain"
                                                    }

                                                    Column {
                                                        id: cardText

                                                        x: medal.x + medal.width + 14
                                                        anchors.verticalCenter: parent.verticalCenter
                                                        width: parent.width - x - 8
                                                        spacing: 5

                                                        StatusLine {
                                                            kind: item.modelData.statusKind || "cold"
                                                            label: item.modelData.status || ""
                                                        }

                                                        MetaLine {
                                                            width: parent.width
                                                            visible: text.length > 0
                                                            text: item.modelData.meta || ""
                                                        }
                                                    }
                                                }
                                            }

                                            Chevron {
                                                anchors.right: parent.right
                                                anchors.rightMargin: 6
                                                anchors.verticalCenter: parent.verticalCenter
                                                expanded: rowItem.expanded
                                                onClicked: root.expandedKey = rowItem.expanded ? "" : (item.modelData.url || "")
                                            }
                                        }

                                        Rectangle {
                                            visible: rowItem.expanded
                                            width: parent.width
                                            height: visible ? cardDetails.height + 14 + 16 : 0
                                            color: HaloTheme.palette.subtleHover

                                            Rectangle {
                                                width: parent.width
                                                height: PixelAlign.hairline
                                                PixelAlign.enabled: true
                                                color: HaloTheme.palette.divider
                                            }

                                            DetailsPanel {
                                                id: cardDetails

                                                x: 16
                                                y: 14
                                                width: parent.width - 32
                                                source: item.modelData
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // How the list was built: who answered, what came back, how it was chosen.
                Column {
                    id: built

                    property bool open: false
                    // Sources per add-on, in the order the add-ons first appear.
                    readonly property var providers: {
                        const names = []
                        const counts = {}
                        for (const entry of root.model.entries) {
                            if (counts[entry.provider] === undefined) {
                                counts[entry.provider] = 0
                                names.push(entry.provider)
                            }
                            counts[entry.provider] += 1
                        }
                        return names.map(name => ({ name: name, count: counts[name] }))
                    }

                    width: parent.width
                    visible: !root.model.loading && root.model.entries.length > 0
                    topPadding: 18
                    spacing: 8

                    LinkButton {
                        text: built.open ? qsTr("Hide how this list was built") : qsTr("How this list was built")
                        onClicked: built.open = !built.open
                    }

                    Column {
                        visible: built.open
                        width: parent.width
                        spacing: 6

                        MonoLabel {
                            text: qsTr("PROVIDERS")
                        }

                        Repeater {
                            model: built.providers

                            Label {
                                required property var modelData

                                text: modelData.name + "  ·  " + (modelData.count === 1 ? qsTr("1 source") : qsTr("%1 sources").arg(modelData.count))
                                font.pixelSize: 13
                            }
                        }

                        MonoLabel {
                            text: qsTr("QUALITY MIX")
                        }

                        Label {
                            text: qsTr("4K %1  ·  Full HD %2  ·  HD %3").arg(root.model.filterCounts[1]).arg(root.model.filterCounts[2]).arg(root.model.filterCounts[3])
                            font.pixelSize: 13
                        }

                        MonoLabel {
                            text: qsTr("HOW HALO CHOSE")
                        }

                        Label {
                            width: parent.width
                            wrapMode: Text.WordWrap
                            text: qsTr("Best quality first, then how soon it starts (already cached before it has to download), then how well the file fits your connection and screen.")
                            font.pixelSize: 13
                            color: HaloTheme.palette.textSecondary
                        }
                    }
                }
            }
        }
    }
}
