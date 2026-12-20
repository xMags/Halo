pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Dialogs
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// Downloads (`Downloads.tsx`, downloads.css), its ink from the page's own
// palette over the app's background: the title, the filters with their counts and the bulk actions; a status card
// that opens on the last minute's speed and the storage they take; what
// failed, what is downloading (each opening on its facts), what waits, and
// a grid of what is ready to watch. The first visit explains how to save.
Item {
    id: root

    required property DownloadsModel model
    required property PlaybackSession playback
    required property Navigator navigator
    required property DialogHost dialogs
    required property ContextMenu contextMenu
    required property SettingsModel settings
    required property Breakpoints breakpoints

    readonly property var page: model.page
    property bool statusOpen: false
    property bool waitingOpen: false
    property string expandedId: ""

    // A finished file deleted outside Halo shows as missing once the page is seen.
    onVisibleChanged: if (visible) model.checkFiles()
    Component.onCompleted: model.checkFiles()

    DownloadsPalette {
        id: colors

        // A QtObject cannot find the theme itself: it reads the page's.
        light: !root.HaloTheme.dark
    }

    function play(jobId) {
        const file = model.fileOf(jobId)
        if (file.length === 0)
            return
        playback.start(model.subjectOf(jobId), { url: file, subtitle: model.subtitleOf(jobId) })
        navigator.push({ name: "player" })
    }

    function chooseSource(jobId) {
        navigator.openSheet(model.subjectOf(jobId))
    }

    function cancel(jobId) {
        dialogs.show({
            title: qsTr("Cancel transfer?"),
            body: qsTr("The partial file and protected request will be removed from this device."),
            primary: qsTr("Cancel transfer"),
            close: qsTr("Keep transfer"),
            destructive: true
        }, confirmed => {
            if (confirmed)
                root.model.cancel(jobId)
        })
    }

    function deleteOne(jobId) {
        dialogs.show({
            title: qsTr("Delete from device?"),
            body: qsTr("This permanently removes the video and its subtitle sidecar from this device."),
            primary: qsTr("Delete"),
            close: qsTr("Cancel"),
            destructive: true
        }, confirmed => {
            if (confirmed)
                root.model.remove(jobId)
        })
    }

    function deleteAll() {
        const count = root.model.count
        if (count === 0)
            return
        dialogs.show({
            title: qsTr("Delete all downloads?"),
            body: count === 1
                ? qsTr("All 1 download goes from this PC, including any still downloading. The files are deleted and cannot be recovered.")
                : qsTr("All %1 downloads go from this PC, including any still downloading. The files are deleted and cannot be recovered.").arg(count),
            primary: qsTr("Delete all"),
            close: qsTr("Cancel"),
            destructive: true,
            defaultButton: "close"
        }, confirmed => {
            if (confirmed)
                root.model.removeAll()
        })
    }

    function togglePauseAll() {
        if (root.model.allPaused) {
            root.model.togglePauseAll()
            return
        }
        dialogs.show({
            title: qsTr("Pause all transfers?"),
            body: qsTr("Every active and queued transfer will stay paused until you resume all."),
            primary: qsTr("Pause all"),
            close: qsTr("Cancel"),
            defaultButton: "primary"
        }, confirmed => {
            if (confirmed)
                root.model.togglePauseAll()
        })
    }

    /// `text` as styled text shows it literally.
    function escaped(text) {
        return text.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
    }

    FolderDialog {
        id: folderPicker

        title: qsTr("Choose where videos are saved")
        currentFolder: root.settings.downloadFolderUrl
        onAccepted: root.settings.setDownloadFolder(selectedFolder)
    }

    // A folder change answers here: its failure shows on this page, its
    // success clears what an earlier failure said.
    Connections {
        target: root.settings

        function onActionFinished(what, error) {
            if (what === "downloads")
                root.model.setActionError(error)
        }
    }

    // ── Shared pieces ──

    // 12 px captions in the page's meta ink.
    component Caption: AppText {
        color: colors.meta
        font.family: HaloTheme.sansFamily
        font.pixelSize: 12
        lineHeightMode: Text.FixedHeight
        lineHeight: 16
        elide: Text.ElideRight
        textFormat: Text.PlainText
    }

    component Strong: AppText {
        // Match the small Segoe semibold headings used in History on Windows.
        readonly property bool tuneWeight: isWindowsVariableSegoe(HaloTheme.sansFamily)

        color: colors.text
        font.family: HaloTheme.sansFamily
        font.pixelSize: 14
        font.weight: tuneWeight ? 525 : Font.DemiBold
        font.letterSpacing: tuneWeight ? 0.12 : 0
        PixelAlign.enabled: tuneWeight
        PixelAlign.baseline: true
        textFormat: Text.PlainText
    }

    // A settings-style card: the card fill and hairline, radius 8.
    component CardBox: Rectangle {
        radius: 8
        color: HaloTheme.palette.cardFill
        border.width: PixelAlign.grid.pixels(1)
        PixelAlign.enabled: true
        border.color: HaloTheme.palette.cardStroke
    }

    component Chevron: Icon {
        property bool open: false

        name: "chevronDown"
        size: 12
        color: colors.meta
        rotation: open ? 180 : 0

        Behavior on rotation {
            NumberAnimation {
                duration: 200
                easing.type: Easing.OutQuad
            }
        }
    }

    // The quiet button of the header (`.btn-subtle`).
    component SubtleButton: T.AbstractButton {
        id: subtle

        property string iconName: ""
        property bool danger: false
        property string tip: ""

        implicitHeight: 32
        implicitWidth: text.length > 0 ? subtleRow.implicitWidth + 22 : 32
        focusPolicy: Qt.TabFocus
        Accessible.name: text

        background: Rectangle {
            radius: 4
            color: subtle.down ? HaloTheme.palette.subtlePressed
                               : (subtle.hovered ? HaloTheme.palette.subtleHover : "transparent")

            FocusRing {
                visible: subtle.visualFocus
            }
        }

        contentItem: Item {
            Row {
                id: subtleRow

                anchors.centerIn: parent
                spacing: 8

                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: subtle.iconName.length > 0
                    name: subtle.iconName.length > 0 ? subtle.iconName : "more"
                    size: 14
                    color: subtle.danger ? colors.danger : colors.text
                }

                AppText {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: text.length > 0
                    text: subtle.text
                    color: subtle.danger ? colors.danger : colors.text
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 14
                    textFormat: Text.PlainText
                    PixelAlign.enabled: true
                    PixelAlign.baseline: true
                }
            }
        }

        ToolTip {
            visible: subtle.hovered && subtle.tip.length > 0
            text: subtle.tip
        }
    }

    // A clickable card header: no plate at rest, the hover wash.
    component CardHeader: T.AbstractButton {
        id: header

        focusPolicy: Qt.TabFocus

        background: Rectangle {
            radius: 7
            color: header.hovered ? HaloTheme.palette.subtleHover : "transparent"

            FocusRing {
                controlRadius: 7
                visible: header.visualFocus
            }
        }
    }

    // WinUI's progress bar: a 1 px track under a 3 px rounded indicator.
    component Progress: Item {
        property real value: 0
        property bool paused: false

        height: 3

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            height: PixelAlign.hairline
            PixelAlign.enabled: true
            color: colors.faint
            opacity: 0.6
        }

        Rectangle {
            width: parent.width * Math.max(0, Math.min(1, parent.value))
            height: 3
            radius: 1.5
            color: parent.paused ? colors.caution : colors.ink

            Behavior on width {
                NumberAnimation {
                    duration: 300
                    easing.type: Easing.OutQuad
                }
            }
        }
    }

    // ── Header ──

    SectionHeader {
        id: head

        // Above the list, which scrolls up under its tab row.
        z: 1
        width: parent.width
        title: qsTr("Downloads")
        gutter: root.breakpoints.gutter
        scrolled: scroll.contentY
        backdrop: scroll
        tabs: {
            const counts = root.model.filterCounts
            return [qsTr("All (%1)").arg(counts[0] || 0), qsTr("Active (%1)").arg(counts[1] || 0),
                    qsTr("Ready (%1)").arg(counts[2] || 0), qsTr("Failed (%1)").arg(counts[3] || 0)]
        }
        currentTab: root.model.filter
        onTabActivated: index => root.model.filter = index

        SubtleButton {
            anchors.verticalCenter: parent.verticalCenter
            visible: root.model.active > 0 || root.model.allPaused
            iconName: root.model.allPaused ? "play" : "pause"
            text: root.model.allPaused ? qsTr("Resume all") : qsTr("Pause all")
            onClicked: root.togglePauseAll()
        }

        SubtleButton {
            anchors.verticalCenter: parent.verticalCenter
            iconName: "folder"
            text: qsTr("Open folder")
            onClicked: root.model.openFolder()
        }

        SubtleButton {
            id: moreButton

            anchors.verticalCenter: parent.verticalCenter
            iconName: "more"
            tip: qsTr("More download actions")
            Accessible.name: qsTr("More download actions")
            onClicked: {
                const at = moreButton.mapToItem(null, 0, moreButton.height + 4)
                root.contextMenu.openAt(at.x, at.y, [
                    { label: qsTr("Change download folder…"), icon: "changeFolder", action: () => folderPicker.open() },
                    { label: qsTr("Retry all failed"), icon: "retry", action: () => root.model.retryFailed() },
                    { separator: true },
                    { label: qsTr("Delete all downloads…"), icon: "delete", danger: true,
                      enabled: root.model.count > 0, action: () => root.deleteAll() }
                ], false)
            }
        }
    }

    // ── Body ──

    SmoothWheel {
        flickable: scroll
    }

    Flickable {
        id: scroll

        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        contentWidth: width
        contentHeight: body.height
        boundsBehavior: Flickable.StopAtBounds
        T.ScrollBar.vertical: ScrollBar {}
        clip: true

        Column {
            id: body

            x: root.breakpoints.gutter
            width: scroll.width - 2 * root.breakpoints.gutter
            topPadding: head.implicitHeight + 4 + 12
            bottomPadding: 40
            spacing: 4

            InfoBar {
                visible: root.model.actionError.length > 0
                width: parent.width
                title: qsTr("Download action failed")
                message: root.model.actionError
            }

            Item {
                visible: root.model.actionError.length > 0
                width: 1
                height: 4
            }

            // The status card: what is going on, opening on speed and storage.
            CardBox {
                visible: !root.page.empty
                width: parent.width
                height: statusColumn.height + 2

                Column {
                    id: statusColumn

                    x: 1
                    y: 1
                    width: parent.width - 2

                    CardHeader {
                        width: parent.width
                        height: 68
                        Accessible.name: qsTr("Transfer details")
                        onClicked: root.statusOpen = !root.statusOpen

                        contentItem: Item {
                            Icon {
                                x: 16
                                anchors.verticalCenter: parent.verticalCenter
                                name: "cloudDownload"
                                size: 20
                                color: colors.ink
                            }

                            Column {
                                x: 52
                                anchors.verticalCenter: parent.verticalCenter
                                width: parent.width - x - detailsLabel.width - 12 - 12 - 16 - 16

                                AppText {
                                    width: parent.width
                                    elide: Text.ElideRight
                                    text: root.page.summary || ""
                                    color: colors.text
                                    font.family: HaloTheme.sansFamily
                                    font.pixelSize: 14
                                    lineHeightMode: Text.FixedHeight
                                    lineHeight: 20
                                    textFormat: Text.PlainText
                                }

                                Caption {
                                    width: parent.width
                                    text: root.page.statusLine || ""
                                }
                            }

                            Caption {
                                id: detailsLabel

                                anchors.right: statusChevron.left
                                anchors.rightMargin: 16
                                anchors.verticalCenter: parent.verticalCenter
                                text: root.statusOpen ? qsTr("Hide details") : qsTr("Details")
                            }

                            Chevron {
                                id: statusChevron

                                anchors.right: parent.right
                                anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                open: root.statusOpen
                            }
                        }
                    }

                    // Speed over the last minute, and the storage beside it.
                    Item {
                        id: statusDetails

                        readonly property bool stacked: width < 760

                        visible: root.statusOpen
                        width: parent.width
                        height: visible ? detailsGrid.height + 14 + 16 : 0

                        Rectangle {
                            width: parent.width
                            height: PixelAlign.hairline
                            PixelAlign.enabled: true
                            color: HaloTheme.palette.cardStroke
                        }

                        Grid {
                            id: detailsGrid

                            readonly property real inner: parent.width - 52 - 16
                            readonly property real speedWidth: statusDetails.stacked ? inner : (inner - 32) * 3 / 5
                            readonly property real storageWidth: statusDetails.stacked ? inner : (inner - 32) * 2 / 5

                            x: 52
                            y: 14
                            columns: statusDetails.stacked ? 1 : 2
                            columnSpacing: 32
                            rowSpacing: 20

                            Column {
                                width: detailsGrid.speedWidth
                                spacing: 8

                                Item {
                                    width: parent.width
                                    height: 20

                                    Strong {
                                        anchors.bottom: parent.bottom
                                        text: qsTr("Speed, last minute")
                                    }

                                    Caption {
                                        anchors.right: parent.right
                                        anchors.bottom: parent.bottom
                                        text: root.page.peak || ""
                                    }
                                }

                                // 28 bars against the window's peak. The bars stay; each
                                // reads its own slot, so a new reading eases them.
                                Item {
                                    id: chart

                                    readonly property var bars: root.page.bars || []
                                    readonly property int slots: 28
                                    // Eased from the second reading on: the first is
                                    // drawn where it stands.
                                    property bool eased: false

                                    width: parent.width
                                    height: 56
                                    Accessible.role: Accessible.Graphic
                                    Accessible.name: qsTr("Throughput over the last minute")
                                    onBarsChanged: if (bars.length > 0 && !eased) Qt.callLater(() => chart.eased = true)

                                    Repeater {
                                        model: chart.slots

                                        Item {
                                            required property int index
                                            readonly property var bar: chart.bars[index] || ({ fraction: 0, opacity: 0 })
                                            // Whole pixels, 2 apart; the rounding shared out.
                                            readonly property real pitch: (chart.width + 2) / chart.slots

                                            x: Math.round(index * pitch)
                                            width: Math.round((index + 1) * pitch) - x - 2
                                            height: chart.height

                                            Rectangle {
                                                anchors.bottom: parent.bottom
                                                width: parent.width
                                                height: parent.height * parent.bar.fraction
                                                topLeftRadius: 3
                                                topRightRadius: 3
                                                bottomLeftRadius: 1
                                                bottomRightRadius: 1
                                                opacity: parent.bar.opacity
                                                gradient: Gradient {
                                                    GradientStop { position: 0; color: colors.accentLight }
                                                    GradientStop { position: 1; color: colors.accent }
                                                }

                                                Behavior on height {
                                                    enabled: chart.eased

                                                    NumberAnimation {
                                                        duration: 500
                                                        easing.type: Easing.BezierSpline
                                                        easing.bezierCurve: [0.4, 0, 0.2, 1, 1, 1]
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }

                                Item {
                                    width: parent.width
                                    height: 16

                                    Caption {
                                        text: qsTr("1 min ago")
                                    }

                                    Caption {
                                        anchors.right: parent.right
                                        text: qsTr("Now")
                                    }
                                }
                            }

                            Column {
                                id: storageBlock

                                readonly property var storage: root.page.storage || ({})

                                width: detailsGrid.storageWidth
                                spacing: 10

                                Strong {
                                    text: qsTr("Storage")
                                }

                                Rectangle {
                                    width: parent.width
                                    height: 6
                                    radius: 3
                                    color: colors.track
                                    clip: true

                                    Row {
                                        Rectangle {
                                            width: storageBlock.width * (storageBlock.storage.storedFraction || 0)
                                            height: 6
                                            color: colors.meta
                                        }

                                        Rectangle {
                                            width: storageBlock.width * (storageBlock.storage.flightFraction || 0)
                                            height: 6
                                            color: colors.ink
                                        }
                                    }
                                }

                                Column {
                                    width: parent.width
                                    spacing: 4

                                    Repeater {
                                        model: [
                                            { swatch: colors.meta, label: qsTr("Downloaded"), value: storageBlock.storage.stored || "" },
                                            { swatch: colors.ink, label: qsTr("Arriving"), value: storageBlock.storage.arriving || "" }
                                        ]

                                        Item {
                                            required property var modelData

                                            width: storageBlock.width
                                            height: 16

                                            Rectangle {
                                                anchors.verticalCenter: parent.verticalCenter
                                                width: 8
                                                height: 8
                                                radius: 2
                                                color: parent.modelData.swatch
                                            }

                                            Caption {
                                                x: 16
                                                text: parent.modelData.label
                                            }

                                            Caption {
                                                anchors.right: parent.right
                                                text: parent.modelData.value
                                            }
                                        }
                                    }

                                    Caption {
                                        text: storageBlock.storage.total || ""
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Item {
                visible: !root.page.empty
                width: 1
                height: 8
            }

            // What failed: what happened, and what can be done.
            Repeater {
                model: root.model.attentionList

                InfoBar {
                    id: failure

                    required property var entry

                    width: body.width
                    title: entry.name
                    message: entry.lead

                    Button {
                        visible: failure.entry.requiresNewSource
                        text: qsTr("Choose another source")
                        onClicked: root.chooseSource(failure.entry.jobId)
                    }

                    Button {
                        visible: failure.entry.canRetry
                        text: qsTr("Try again")
                        onClicked: root.model.resume(failure.entry.jobId)
                    }

                    Button {
                        kind: Button.Kind.SubtleDanger
                        text: qsTr("Remove")
                        onClicked: root.cancel(failure.entry.jobId)
                    }
                }
            }

            Strong {
                visible: (root.page.running || []).length > 0
                topPadding: 8
                bottomPadding: 6
                text: qsTr("Downloading")
            }

            // What is downloading or paused, each opening on its facts.
            Repeater {
                model: root.model.runningList

                CardBox {
                    id: runCard

                    required property var entry
                    readonly property bool open: root.expandedId === entry.jobId
                    readonly property bool paused: entry.status === "paused"
                    readonly property var meta: entry.transferMeta || []

                    width: body.width
                    height: runColumn.height + 2

                    Column {
                        id: runColumn

                        x: 1
                        y: 1
                        width: parent.width - 2

                        Item {
                            width: parent.width
                            height: 74

                            CardHeader {
                                id: runHeader

                                width: parent.width - actions.width - 8
                                height: parent.height
                                Accessible.name: runCard.entry.name
                                onClicked: root.expandedId = runCard.open ? "" : runCard.entry.jobId

                                ToolTip {
                                    visible: runHeader.hovered
                                    text: qsTr("Details")
                                }

                                contentItem: Item {
                                    ArtImage {
                                        id: thumb

                                        x: 16
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 96
                                        height: 54
                                        radius: 4
                                        source: runCard.entry.artwork || ""
                                    }

                                    Column {
                                        x: thumb.x + thumb.width + 16
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: parent.width - x - 16 - 12 - 12
                                        spacing: 6

                                        AppText {
                                            width: parent.width
                                            elide: Text.ElideRight
                                            textFormat: Text.StyledText
                                            // Styled text: both parts are escaped, as they come from add-ons.
                                            text: root.escaped(runCard.entry.name)
                                                  + (runCard.entry.episodeLabel.length > 0
                                                     ? "<font color=\"" + colors.meta + "\">  " + root.escaped(runCard.entry.episodeLabel) + "</font>" : "")
                                            color: colors.text
                                            font.family: HaloTheme.sansFamily
                                            font.pixelSize: 14
                                        }

                                        Progress {
                                            width: parent.width
                                            value: runCard.entry.progress
                                            paused: runCard.paused
                                        }

                                        // The facts 14 px apart; a slow transfer's last one (its
                                        // time left) in the caution tone.
                                        Row {
                                            width: parent.width
                                            spacing: 14
                                            clip: true

                                            Repeater {
                                                model: runCard.meta

                                                Caption {
                                                    required property string modelData
                                                    required property int index

                                                    textFormat: Text.PlainText
                                                    text: modelData
                                                    color: runCard.entry.tone === "critical"
                                                        ? HaloTheme.palette.critical
                                                        : runCard.entry.tone === "caution" && index === runCard.meta.length - 1
                                                            ? colors.caution : colors.meta
                                                }
                                            }
                                        }
                                    }

                                    Chevron {
                                        anchors.right: parent.right
                                        anchors.rightMargin: 12
                                        anchors.verticalCenter: parent.verticalCenter
                                        open: runCard.open
                                    }
                                }
                            }

                            Row {
                                id: actions

                                anchors.right: parent.right
                                anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 4

                                Button {
                                    id: runPause

                                    visible: runCard.entry.canPause || runCard.paused
                                    width: 36
                                    iconName: runCard.paused ? "play" : "pause"
                                    Accessible.name: runCard.paused ? qsTr("Resume transfer") : qsTr("Pause transfer")
                                    onClicked: runCard.paused ? root.model.resume(runCard.entry.jobId)
                                                              : root.model.pause(runCard.entry.jobId)

                                    ToolTip {
                                        visible: runPause.hovered
                                        text: runCard.paused ? qsTr("Resume") : qsTr("Pause")
                                    }
                                }

                                SubtleButton {
                                    id: runMore

                                    iconName: "more"
                                    tip: qsTr("More actions")
                                    Accessible.name: qsTr("More actions")
                                    onClicked: {
                                        const at = runMore.mapToItem(null, 0, runMore.height + 4)
                                        // Taken now: the card can be gone before an item is picked.
                                        const jobId = runCard.entry.jobId
                                        root.contextMenu.openAt(at.x, at.y, [
                                            { label: qsTr("Choose another source"), icon: "switchSource",
                                              action: () => root.chooseSource(jobId) },
                                            { separator: true },
                                            { label: qsTr("Cancel download"), icon: "delete", danger: true,
                                              action: () => root.cancel(jobId) }
                                        ], false)
                                    }
                                }
                            }
                        }

                        // The facts under an opened row, lined up under the text.
                        Repeater {
                            model: runCard.open ? [
                                { label: qsTr("Quality"), value: runCard.entry.qualityLine },
                                { label: qsTr("Downloaded"), value: runCard.entry.downloadedLine },
                                { label: qsTr("Subtitle"), value: runCard.entry.subs },
                                { label: qsTr("Added"), value: runCard.entry.added },
                                { label: qsTr("File"), value: runCard.entry.fileName, tip: true }
                            ] : []

                            Item {
                                id: factRow

                                required property var modelData

                                width: runColumn.width
                                height: 40

                                Rectangle {
                                    width: parent.width
                                    height: PixelAlign.hairline
                                    PixelAlign.enabled: true
                                    color: HaloTheme.palette.cardStroke
                                }

                                AppText {
                                    id: factLabel

                                    x: 128
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: parent.modelData.label
                                    color: colors.text
                                    font.family: HaloTheme.sansFamily
                                    font.pixelSize: 14
                                    textFormat: Text.PlainText
                                }

                                AppText {
                                    id: factValue

                                    anchors.right: parent.right
                                    anchors.rightMargin: 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: parent.width - factLabel.x - factLabel.width - 16 - 16
                                    horizontalAlignment: Text.AlignRight
                                    elide: Text.ElideRight
                                    text: parent.modelData.value
                                    color: colors.meta
                                    font.family: HaloTheme.sansFamily
                                    font.pixelSize: 14
                                    textFormat: Text.PlainText

                                    HoverHandler {
                                        id: factHover

                                        enabled: factRow.modelData.tip === true
                                    }

                                    ToolTip {
                                        visible: factHover.hovered
                                        text: factValue.text
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // What waits its turn, folded under one header.
            CardBox {
                id: waitingCard

                readonly property var rows: root.page.waiting || []

                visible: rows.length > 0
                width: parent.width
                height: waitingColumn.height + 2

                Column {
                    id: waitingColumn

                    x: 1
                    y: 1
                    width: parent.width - 2

                    CardHeader {
                        width: parent.width
                        height: 52
                        Accessible.name: qsTr("Up next")
                        onClicked: root.waitingOpen = !root.waitingOpen

                        contentItem: Item {
                            Icon {
                                x: 16
                                anchors.verticalCenter: parent.verticalCenter
                                name: "queue"
                                size: 16
                                color: colors.text
                            }

                            AppText {
                                x: 48
                                anchors.verticalCenter: parent.verticalCenter
                                text: qsTr("Up next")
                                color: colors.text
                                font.family: HaloTheme.sansFamily
                                font.pixelSize: 14
                                textFormat: Text.PlainText
                            }

                            Caption {
                                anchors.right: waitingChevron.left
                                anchors.rightMargin: 16
                                anchors.verticalCenter: parent.verticalCenter
                                text: qsTr("%1 waiting").arg(waitingCard.rows.length)
                            }

                            Chevron {
                                id: waitingChevron

                                anchors.right: parent.right
                                anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                open: root.waitingOpen
                            }
                        }
                    }

                    Repeater {
                        model: root.waitingOpen ? root.model.waitingList : null

                        Item {
                            id: waitingRow

                            required property var entry

                            width: waitingColumn.width
                            height: 44

                            Rectangle {
                                width: parent.width
                                height: PixelAlign.hairline
                                PixelAlign.enabled: true
                                color: HaloTheme.palette.cardStroke
                            }

                            AppText {
                                x: 48
                                anchors.verticalCenter: parent.verticalCenter
                                width: waitingSize.x - x - 12
                                elide: Text.ElideRight
                                text: waitingRow.entry.name + (waitingRow.entry.episodeLabel.length > 0 ? "  " + waitingRow.entry.episodeLabel : "")
                                color: colors.text
                                font.family: HaloTheme.sansFamily
                                font.pixelSize: 14
                                textFormat: Text.PlainText
                            }

                            Caption {
                                id: waitingSize

                                anchors.right: removeWaiting.left
                                anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                text: waitingRow.entry.downloadedLine
                            }

                            SubtleButton {
                                id: removeWaiting

                                anchors.right: parent.right
                                anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                iconName: "delete"
                                danger: true
                                tip: qsTr("Remove from the queue")
                                Accessible.name: qsTr("Remove from the queue")
                                onClicked: root.cancel(waitingRow.entry.jobId)
                            }
                        }
                    }
                }
            }

            // Ready to watch: cards across the row, 320 at the least.
            Column {
                id: readySection

                readonly property var rows: root.page.ready || []
                readonly property int columns: Math.max(1, Math.floor((width + 16) / (320 + 16)))
                readonly property real cardWidth: (width - (columns - 1) * 16) / columns

                visible: rows.length > 0
                width: parent.width
                topPadding: 12
                spacing: 12

                Row {
                    spacing: 8

                    Strong {
                        text: qsTr("Ready to watch")
                    }

                    AppText {
                        text: root.page.readyHeadline || ""
                        color: colors.meta
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 14
                        textFormat: Text.PlainText
                    }
                }

                Grid {
                    columns: readySection.columns
                    columnSpacing: 16
                    rowSpacing: 16

                    Repeater {
                        model: root.model.readyList

                        T.AbstractButton {
                            id: readyCard

                            required property var entry
                            readonly property real artHeight: Math.round(width * 9 / 16 * PixelAlign.grid.ratio) / PixelAlign.grid.ratio

                            width: readySection.cardWidth
                            height: artHeight + 10 + readyText.height
                            hoverEnabled: true
                            focusPolicy: Qt.TabFocus
                            Accessible.name: entry.name
                            onClicked: root.play(entry.jobId)

                            function showMenu(x, y) {
                                const at = readyCard.mapToItem(null, x, y)
                                // Taken now: the card can be gone before an item is picked.
                                const entry = readyCard.entry
                                const items = [{ label: qsTr("Play offline"), icon: "play", action: () => root.play(entry.jobId) }]
                                if (entry.metaId.length > 0 && entry.mediaType.length > 0)
                                    items.push({ label: qsTr("View details"), icon: "info",
                                                 action: () => root.navigator.push({ name: "detail", type: entry.mediaType, id: entry.metaId }) })
                                items.push({ label: qsTr("Show in folder"), icon: "folder", action: () => root.model.showInFolder(entry.jobId) })
                                items.push({ separator: true })
                                items.push({ label: qsTr("Delete from this PC"), icon: "delete", danger: true,
                                             action: () => root.deleteOne(entry.jobId) })
                                root.contextMenu.openAt(at.x, at.y, items, false)
                            }

                            TapHandler {
                                acceptedButtons: Qt.RightButton
                                onTapped: eventPoint => readyCard.showMenu(eventPoint.position.x, eventPoint.position.y)
                            }

                            Keys.onMenuPressed: readyCard.showMenu(readyCard.width / 2, readyCard.artHeight / 2)

                            contentItem: Item {
                                // The art leans in under the pointer; the frame stays put.
                                ArtImage {
                                    width: parent.width
                                    height: readyCard.artHeight
                                    radius: 12
                                    source: readyCard.entry.artwork || ""
                                    placeholder: readyCard.entry.mediaType === "series" ? "series" : "movie"
                                    zoom: readyCard.hovered ? 1.04 : 1
                                }

                                // The title's logo, bottom left over a fade that keeps
                                // a coloured wordmark readable; it says what the
                                // title would. Fixed to the frame, so the zoom does
                                // not move it, and at most 45% of the art's width.
                                Rectangle {
                                    width: parent.width
                                    height: readyCard.artHeight
                                    radius: 12
                                    opacity: cardLogo.shown ? 1 : 0
                                    gradient: Gradient {
                                        GradientStop { position: 0.4; color: "transparent" }
                                        GradientStop { position: 1; color: Qt.rgba(0, 0, 0, 0.65) }
                                    }

                                    Behavior on opacity {
                                        NumberAnimation {
                                            duration: 167
                                        }
                                    }
                                }

                                Image {
                                    id: cardLogo

                                    readonly property bool shown: status === Image.Ready
                                    readonly property real fit: Math.min(parent.width * 0.45 / Math.max(1, implicitWidth),
                                                                         56 / Math.max(1, implicitHeight))

                                    x: 14
                                    y: readyCard.artHeight - 12 - height
                                    width: implicitWidth * fit
                                    height: implicitHeight * fit
                                    opacity: shown ? 1 : 0
                                    // The logo saved beside the video first, else the online one.
                                    source: readyCard.entry.logo || ""
                                    asynchronous: true
                                    mipmap: true

                                    Behavior on opacity {
                                        NumberAnimation {
                                            duration: 167
                                        }
                                    }
                                }

                                Rectangle {
                                    width: parent.width
                                    height: readyCard.artHeight
                                    radius: 12
                                    color: "transparent"
                                    border.width: PixelAlign.grid.pixels(1)
                                    PixelAlign.enabled: true
                                    border.color: readyCard.hovered ? colors.cardHoverStroke : colors.border

                                    Behavior on border.color {
                                        ColorAnimation {
                                            duration: 150
                                        }
                                    }
                                }

                                Rectangle {
                                    anchors.fill: undefined
                                    width: parent.width + 8
                                    height: readyCard.artHeight + 8
                                    x: -4
                                    y: -4
                                    radius: 14
                                    visible: readyCard.visualFocus
                                    color: "transparent"
                                    border.width: PixelAlign.grid.pixels(2)
                                    PixelAlign.enabled: true
                                    border.color: colors.accentLight
                                }

                                // The quality, gold for 4K.
                                Rectangle {
                                    visible: readyCard.entry.qualityBadge.length > 0
                                    x: 8
                                    y: 8
                                    width: qualityText.implicitWidth + 14
                                    height: qualityText.implicitHeight + 6
                                    radius: 6
                                    color: readyCard.entry.qualityGold ? colors.gold : Qt.rgba(10 / 255, 12 / 255, 17 / 255, 0.8)

                                    AppText {
                                        id: qualityText

                                        anchors.centerIn: parent
                                        text: readyCard.entry.qualityBadge
                                        color: readyCard.entry.qualityGold ? colors.goldInk : "#f4f6fb"
                                        font.family: HaloTheme.monoFamily
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                        font.letterSpacing: 0.44
                                        textFormat: Text.PlainText
                                    }
                                }

                                Rectangle {
                                    visible: readyCard.entry.episodeLabel.length > 0
                                    x: parent.width - width - 8
                                    y: 8
                                    width: episodeText.implicitWidth + 14
                                    height: episodeText.implicitHeight + 6
                                    radius: 6
                                    color: Qt.rgba(10 / 255, 12 / 255, 17 / 255, 0.8)

                                    AppText {
                                        id: episodeText

                                        anchors.centerIn: parent
                                        text: readyCard.entry.episodeLabel
                                        color: "#f4f6fb"
                                        font.family: HaloTheme.monoFamily
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                        font.letterSpacing: 0.44
                                        textFormat: Text.PlainText
                                    }
                                }

                                // Play, on the art's corner, under the pointer or the focus.
                                Rectangle {
                                    x: parent.width - width - 10
                                    y: readyCard.artHeight - height - 10
                                    width: 34
                                    height: 34
                                    radius: 17
                                    color: Qt.rgba(244 / 255, 246 / 255, 251 / 255, 0.92)
                                    opacity: readyCard.hovered || readyCard.visualFocus ? 1 : 0

                                    HoverHandler {
                                        id: playHover
                                    }

                                    ToolTip {
                                        visible: playHover.hovered
                                        text: qsTr("Play offline")
                                    }

                                    Behavior on opacity {
                                        NumberAnimation {
                                            duration: 150
                                        }
                                    }

                                    Icon {
                                        anchors.centerIn: parent
                                        name: "play"
                                        size: 14
                                        color: "#0a0c11"
                                    }
                                }

                                Column {
                                    id: readyText

                                    x: 2
                                    y: readyCard.artHeight + 10
                                    width: parent.width - 4
                                    spacing: 3

                                    Strong {
                                        width: parent.width
                                        visible: !cardLogo.shown
                                        elide: Text.ElideRight
                                        text: readyCard.entry.name
                                        font.pixelSize: 15
                                    }

                                    AppText {
                                        width: parent.width
                                        visible: text.length > 0
                                        elide: Text.ElideRight
                                        text: readyCard.entry.cardSub
                                        color: colors.meta
                                        font.family: HaloTheme.sansFamily
                                        font.pixelSize: 13
                                        textFormat: Text.PlainText
                                    }

                                    AppText {
                                        width: parent.width
                                        topPadding: 2
                                        elide: Text.ElideRight
                                        text: readyCard.entry.cardMeta
                                        color: colors.dim
                                        font.family: HaloTheme.monoFamily
                                        font.pixelSize: 12
                                        textFormat: Text.PlainText
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // First run: how saving works.
            Column {
                visible: root.page.empty === true
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(560, parent.width)
                topPadding: 48
                spacing: 20

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 64
                    height: 64
                    radius: 16
                    color: HaloTheme.palette.accentTint

                    Icon {
                        anchors.centerIn: parent
                        name: "cloudDownload"
                        size: 30
                        color: colors.ink
                    }
                }

                Column {
                    width: parent.width
                    spacing: 6

                    AppText {
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        text: qsTr("Watch without a connection")
                        color: colors.text
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 20
                        font.weight: Font.DemiBold
                        textFormat: Text.PlainText
                    }

                    AppText {
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        text: qsTr("Save a movie or an episode to this PC and it plays here even when you are offline.")
                        color: colors.meta
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 14
                        textFormat: Text.PlainText
                    }
                }

                Column {
                    width: parent.width
                    spacing: 4

                    Repeater {
                        model: [
                            qsTr("Open a movie or an episode from Library or Search."),
                            qsTr("Pick a source, then choose Save for offline instead of Play."),
                            qsTr("It downloads in the background and picks up again if you close Halo.")
                        ]

                        CardBox {
                            id: step

                            required property string modelData
                            required property int index

                            width: parent.width
                            height: Math.max(52, stepText.implicitHeight + 28)

                            Rectangle {
                                x: 16
                                anchors.verticalCenter: parent.verticalCenter
                                width: 22
                                height: 22
                                radius: 11
                                color: "transparent"
                                border.width: PixelAlign.grid.pixels(1)
                                PixelAlign.enabled: true
                                border.color: colors.ink

                                AppText {
                                    anchors.centerIn: parent
                                    text: step.index + 1
                                    color: colors.ink
                                    font.family: HaloTheme.sansFamily
                                    font.pixelSize: 12
                                }
                            }

                            AppText {
                                id: stepText

                                x: 16 + 22 + 16
                                anchors.verticalCenter: parent.verticalCenter
                                width: parent.width - x - 16
                                wrapMode: Text.Wrap
                                text: step.modelData
                                color: colors.text
                                font.family: HaloTheme.sansFamily
                                font.pixelSize: 14
                                textFormat: Text.PlainText
                            }
                        }
                    }
                }

                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 8

                    Button {
                        kind: Button.Kind.Accent
                        text: qsTr("Browse your library")
                        onClicked: root.navigator.setRoot("library")
                    }

                    Button {
                        text: qsTr("Choose download folder")
                        onClicked: folderPicker.open()
                    }
                }
            }

            // A filter with nothing in it.
            CardBox {
                visible: root.page.noMatches === true
                width: parent.width
                height: 98

                Column {
                    anchors.centerIn: parent
                    spacing: 4

                    Strong {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: qsTr("Nothing in this filter")
                    }

                    AppText {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: root.model.noMatchesText
                        color: colors.meta
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 14
                        textFormat: Text.PlainText
                    }
                }
            }
        }
    }
}
