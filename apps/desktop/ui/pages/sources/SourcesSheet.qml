pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The sources sheet: a 640 px panel at the right edge over a scrim, listing
// every source the add-ons offer for one video, ranked for this device. A
// short header names the video; below it one scrolling column holds the
// saved copy, the banner when add-ons did not answer, the quality pills and
// the sort, then the best pick with Play and Save and the rest grouped by
// provider (under Recommended the sources that must download first wait
// behind one row); the footer says how the list was built.
//
// The keyboard: Up and Down move the outlined card (the pick first), Right
// opens its details and Left closes them, Enter plays it unless a button has
// the focus, Escape closes the sheet.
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
    readonly property var pick: listing.pick || ({})
    readonly property bool hasPick: !model.loading && Object.keys(pick).length > 0
    readonly property bool poolEmpty: (model.filterCounts[0] || 0) === 0
    readonly property bool filteredEmpty: (model.filterCounts[model.filter] || 0) === 0
    readonly property bool emptyShown: !model.loading && (poolEmpty || filteredEmpty)
    // Read again whenever the downloads change or move: a saved copy plays
    // without the network, and a source being saved wears its progress.
    readonly property int downloadsRevision: downloads.count + downloads.active + (downloads.page ? 1 : 0)
    readonly property var savedCopy: downloadsRevision >= 0 ? downloads.copyOf(subject.videoId || "") : ({})
    readonly property bool hasCopy: Object.keys(savedCopy).length > 0

    property string expandedKey: ""
    property bool pickExpanded: false
    /// The outlined card: a source's url, or empty for the pick (none when
    /// there is no pick).
    property string selectedKey: ""
    /// The source something was just copied from, and what: "link" or "file".
    property string copiedKey: ""
    property string copiedWhat: ""
    /// What had the keyboard before the sheet took it, to hand it back.
    property Item focusBefore: null

    visible: shown || sheetLayer.opacity > 0
    enabled: shown

    onShownChanged: {
        if (shown) {
            resetView()
            model.load(navigator.sheet)
            // The keyboard comes to the sheet, so the arrows and Escape work
            // at once and Tab starts among its own controls.
            focusBefore = Window.activeFocusItem
            forceActiveFocus(Qt.OtherFocusReason)
        } else {
            if (focusBefore && focusBefore.visible)
                focusBefore.forceActiveFocus(Qt.OtherFocusReason)
            focusBefore = null
        }
    }

    // ── Motion: a short slide and fade in, quicker out ──

    states: State {
        name: "open"
        when: root.shown

        PropertyChanges {
            scrim.opacity: 1
            sheetLayer.opacity: 1
            sheetLayer.slide: 0
        }
    }

    transitions: [
        Transition {
            to: "open"

            ParallelAnimation {
                NumberAnimation {
                    target: scrim
                    property: "opacity"
                    from: 0
                    duration: 180
                    easing.type: Easing.OutCubic
                }
                NumberAnimation {
                    target: sheetLayer
                    property: "slide"
                    from: 28
                    duration: 240
                    easing.type: Easing.OutCubic
                }
                NumberAnimation {
                    target: sheetLayer
                    property: "opacity"
                    from: 0.4
                    duration: 240
                }
            }
        },
        Transition {
            from: "open"

            SequentialAnimation {
                ParallelAnimation {
                    NumberAnimation {
                        target: scrim
                        property: "opacity"
                        duration: 160
                    }
                    NumberAnimation {
                        target: sheetLayer
                        property: "slide"
                        duration: 160
                        easing.type: Easing.InCubic
                    }
                    NumberAnimation {
                        target: sheetLayer
                        property: "opacity"
                        duration: 160
                    }
                }
                // The list stays as it was while it leaves.
                ScriptAction {
                    script: {
                        if (!root.shown)
                            root.model.clear()
                    }
                }
            }
        }
    ]

    // ── Keyboard ──

    Keys.onEscapePressed: navigator.closeSheet()
    Keys.onUpPressed: moveSelection(-1)
    Keys.onDownPressed: moveSelection(1)
    Keys.onRightPressed: expandSelected()
    Keys.onLeftPressed: collapseSelected()
    Keys.onReturnPressed: event => enterPressed(event)
    Keys.onEnterPressed: event => enterPressed(event)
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

    /// Enter on a focused button is that button's (a row plays itself, a
    /// chevron opens its details); anywhere else it plays the outlined card.
    function enterPressed(event) {
        const button = Window.activeFocusItem as T.AbstractButton
        if (button && holds(button)) {
            button.clicked()
        } else {
            playSelected()
        }
        event.accepted = true
    }

    function resetView() {
        expandedKey = ""
        pickExpanded = false
        selectedKey = ""
        copiedKey = ""
    }

    /// Every source row in list order.
    function rows() {
        return (listing.items || []).filter(item => item.kind === "row")
    }

    function rowFor(key) {
        return rows().find(row => (row.url || "") === key)
    }

    function moveSelection(delta) {
        const stops = (hasPick ? [""] : []).concat(rows().map(row => row.url || ""))
        if (stops.length === 0)
            return
        const at = stops.indexOf(selectedKey)
        // Nothing outlined yet lands on the first card rather than past it.
        const next = at < 0 ? 0 : Math.max(0, Math.min(stops.length - 1, at + delta))
        selectedKey = stops[next]
        revealSelection()
    }

    function toggleRow(key) {
        if (!rowFor(key))
            return
        copiedKey = ""
        pickExpanded = false
        expandedKey = expandedKey === key ? "" : key
        selectedKey = key
    }

    function togglePick() {
        if (!hasPick)
            return
        copiedKey = ""
        pickExpanded = !pickExpanded
        expandedKey = ""
        selectedKey = ""
    }

    function expandSelected() {
        if (selectedKey === "") {
            if (hasPick && !pickExpanded)
                togglePick()
            return
        }
        if (expandedKey !== selectedKey)
            toggleRow(selectedKey)
    }

    function collapseSelected() {
        if (pickExpanded) {
            togglePick()
            return
        }
        if (expandedKey.length > 0)
            toggleRow(expandedKey)
    }

    function playSelected() {
        const row = selectedKey.length > 0 ? rowFor(selectedKey) : undefined
        if (row)
            play(row)
        else if (hasPick)
            play(pick)
    }

    /// Keeps the outlined card in view: once it comes within 12 px of an edge
    /// the list moves so that it sits 28 px below the top.
    function revealSelection() {
        if (selectedKey.length === 0) {
            scroller.positionViewAtBeginning()
            return
        }
        const items = listing.items || []
        const index = items.findIndex(item => item.kind === "row" && (item.url || "") === selectedKey)
        if (index < 0)
            return
        // A row far from the view is not built yet: brought in first.
        if (!scroller.itemAtIndex(index))
            scroller.positionViewAtIndex(index, ListView.Contain)
        const card = scroller.itemAtIndex(index)
        if (!card)
            return
        // The view's content starts above 0, by the header's height.
        const top = card.y - scroller.contentY
        const bottom = top + card.height
        if (top >= 12 && bottom <= scroller.height - 12)
            return
        const nearest = scroller.originY
        const furthest = Math.max(nearest, scroller.originY + scroller.contentHeight - scroller.height)
        scroller.contentY = Math.min(furthest, Math.max(nearest, scroller.contentY + top - 28))
    }

    function play(source) {
        root.sourceChosen(source, root.subject)
    }

    /// Puts the source's stream address ("link") or file name ("file") on
    /// the clipboard.
    function copyFrom(source, what) {
        const text = what === "link" ? (source.url || "") : (source.file || "")
        if (text.length === 0)
            return
        root.copyRequested(text)
        copiedKey = source.url || ""
        copiedWhat = what
    }

    function copiedFrom(key) {
        return copiedKey.length > 0 && copiedKey === key ? copiedWhat : ""
    }

    function saveStateFor(source) {
        // Bound to the downloads so a running save updates its label.
        return downloadsRevision >= 0 && (source.url || "").length > 0
            ? downloads.saveStateOf(subject.videoId || "", source.releaseFile || "")
            : ({})
    }

    function setFilter(index) {
        if (model.filter === index)
            return
        resetView()
        model.filter = index
    }

    function setSort(index) {
        if (model.sort === index)
            return
        resetView()
        model.sort = index
    }

    function retry() {
        resetView()
        model.retry()
    }

    // ── Scrim: a click anywhere off the sheet closes it ──

    Rectangle {
        id: scrim

        anchors.fill: parent
        opacity: 0
        color: Qt.rgba(0, 0, 0, 0x6b / 255)

        TapHandler {
            onTapped: root.navigator.closeSheet()
        }
    }

    // ── Shared pieces ──

    // `.sx-close`, the banner's action, the reveal row: no fill until the
    // pointer is over it.
    component QuietButton: T.AbstractButton {
        id: quiet

        property color ink: HaloTheme.palette.accent
        property real cornerRadius: 4

        implicitWidth: quietText.implicitWidth
        implicitHeight: quietText.implicitHeight
        focusPolicy: Qt.TabFocus
        hoverEnabled: true
        Accessible.name: text

        background: Rectangle {
            radius: quiet.cornerRadius
            color: quiet.hovered || quiet.down ? HaloTheme.palette.controlHover : "transparent"

            FocusRing {
                controlRadius: quiet.cornerRadius
                visible: quiet.visualFocus
            }
        }

        contentItem: AppText {
            id: quietText

            opacity: quiet.down ? 0.7 : 1
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: quiet.text
            color: quiet.ink
            font.family: HaloTheme.sansFamily
            font.pixelSize: 14
            textFormat: Text.PlainText
            PixelAlign.enabled: true
            PixelAlign.baseline: true
        }
    }

    component SkeletonBar: Rectangle {
        radius: 4
        color: HaloTheme.palette.subtleHover
    }

    // A placeholder card while the add-ons are asked.
    component SkeletonCard: Rectangle {
        id: skeleton

        required property int index
        readonly property var widths: [[150, 238, 190], [132, 252, 176], [164, 220, 198], [140, 230, 182]][index]

        width: parent ? parent.width : 0
        height: 72
        radius: 10
        // Each card a little fainter down the stack.
        opacity: [1, 0.78, 0.56, 0.34][index]
        color: HaloTheme.palette.cardFill
        border.width: PixelAlign.grid.pixels(1)
        PixelAlign.enabled: true
        border.color: HaloTheme.palette.cardStroke

        Column {
            x: 14
            anchors.verticalCenter: parent.verticalCenter

            SkeletonBar {
                width: 52
                height: 15

                // One pulse, a beat later per card down the stack.
                SequentialAnimation on opacity {
                    running: root.model.loading && root.visible
                    PauseAnimation {
                        duration: skeleton.index * 100
                    }
                    SequentialAnimation {
                        loops: Animation.Infinite
                        NumberAnimation { from: 0.55; to: 1; duration: 1300 }
                        NumberAnimation { from: 1; to: 0.55; duration: 1300 }
                    }
                }
            }

            Item {
                width: 1
                height: 7
            }

            SkeletonBar {
                width: 66
                height: 9
            }
        }

        Column {
            x: 14 + 96 + 14
            anchors.verticalCenter: parent.verticalCenter
            spacing: 9

            SkeletonBar {
                width: skeleton.widths[0]
                height: 11
            }

            SkeletonBar {
                width: skeleton.widths[1]
                height: 10
            }

            SkeletonBar {
                width: skeleton.widths[2]
                height: 8
            }
        }
    }

    // ── The sheet ──

    Item {
        id: sheetLayer

        /// How far right of its place the sheet sits while it slides.
        property real slide: 28

        readonly property real shadowWidth: 34

        x: root.width - width + slide
        width: panel.width + shadowWidth
        height: root.height
        opacity: 0

        // The sheet's shadow over the page.
        Rectangle {
            width: sheetLayer.shadowWidth
            height: parent.height
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: Qt.rgba(0, 0, 0, 0) }
                GradientStop { position: 1; color: Qt.rgba(0, 0, 0, 0x57 / 255) }
            }
        }

        // One width at every window size: the window's minimum is wider.
        Rectangle {
            id: panel

            x: sheetLayer.shadowWidth
            width: Math.min(640, root.width)
            height: parent.height
            color: HaloTheme.palette.window

            // Swallows clicks so the scrim does not see them.
            TapHandler {}

            Rectangle {
                width: PixelAlign.hairline
                PixelAlign.enabled: true
                height: parent.height
                color: HaloTheme.palette.divider
            }

            // Everything inside the 1 px stroke on the left.
            Item {
                id: inner

                x: 1
                width: parent.width - 1
                height: parent.height

                // The header: the title, one count line, and the close button.
                Item {
                    id: head

                    width: parent.width
                    height: Math.max(headText.height, 32) + 24 + 16

                    Column {
                        id: headText

                        x: 32
                        y: 24
                        width: parent.width - 32 - 16 - 32 - 32

                        AppText {
                            width: parent.width
                            bottomPadding: 4
                            visible: text.length > 0
                            elide: Text.ElideRight
                            text: {
                                const title = root.subject.title || ""
                                const show = root.subject.showName || ""
                                const episode = Format.episodeLabel(root.subject.episodeLabel || "")
                                const redundant = show.length === 0 || show === title
                                if (episode.length === 0)
                                    return redundant ? "" : show
                                return redundant ? episode : episode + " · " + show
                            }
                            color: HaloTheme.palette.textTertiary
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 13
                            font.letterSpacing: 0.78
                            textFormat: Text.PlainText
                        }

                        // Two lines before it gives up: episode titles run long.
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
                            lineHeight: 28.8
                            textFormat: Text.PlainText
                        }

                        AppText {
                            width: parent.width - playsLeft.width
                            topPadding: 5
                            visible: text.length > 0
                            elide: Text.ElideRight
                            text: root.model.summary
                            color: HaloTheme.palette.textTertiary
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 14
                            textFormat: Text.PlainText
                        }
                    }

                    // How many plays the account has left, level with the summary.
                    Row {
                        id: playsLeft

                        readonly property var meter: root.model.allowance.meter

                        objectName: "playsLeft"
                        visible: meter.text !== undefined && !root.model.blocked
                        x: parent.width - 32 - width
                        y: headText.y + headText.height - height
                        spacing: 10

                        PlayMeterBars {
                            anchors.verticalCenter: parent.verticalCenter
                            meter: playsLeft.meter
                            barHeight: 3
                        }

                        AppText {
                            anchors.verticalCenter: parent.verticalCenter
                            text: playsLeft.meter.text || ""
                            color: playsLeft.meter.tone === "low" ? HaloTheme.palette.caution
                                                                  : HaloTheme.palette.textPrimary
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
                        focusPolicy: Qt.TabFocus
                        hoverEnabled: true
                        Accessible.name: qsTr("Close sources")
                        onClicked: root.navigator.closeSheet()

                        background: Rectangle {
                            radius: 4
                            color: closeButton.hovered || closeButton.down ? HaloTheme.palette.controlHover : "transparent"

                            FocusRing {
                                visible: closeButton.visualFocus
                            }
                        }

                        contentItem: Item {
                            opacity: closeButton.down ? 0.7 : 1

                            Icon {
                                anchors.centerIn: parent
                                name: "close"
                                size: 12
                                color: HaloTheme.palette.textSecondary
                            }
                        }

                        ToolTip {
                            visible: closeButton.hovered
                            text: qsTr("Close")
                        }
                    }
                }

                // Everything below the header scrolls as one column.
                SmoothWheel {
                    flickable: scroller
                }

                // A list builds only the rows near the view: a long list
                // of sources built every row at once and scrolled slowly.
                // Everything above the rows is its header.
                ListView {
                    id: scroller

                    /// How far below the top of the content the view sits, as
                    /// last scrolled; a header that changes height leaves it.
                    property real topOffset: 0
                    /// The header's height as the view last laid it out.
                    property real headerSeen: 0

                    /// A ListView keeps its rows in place when its header
                    /// changes height, so the header grows upward: the pick
                    /// opening would push its own top out of view. While the
                    /// view shows any of the header, it stays the same
                    /// distance from the top instead, so the header opens
                    /// downward. Done as the origin moves, before the frame is
                    /// drawn, so the jump is never seen.
                    function keepHeaderTop() {
                        if (headerSeen <= 0 || topOffset >= headerSeen)
                            return
                        const furthest = Math.max(originY, originY + contentHeight - height)
                        contentY = Math.min(furthest, originY + topOffset)
                        // The content's new height may land after the origin.
                        Qt.callLater(stayInBounds)
                    }

                    function stayInBounds() {
                        const furthest = Math.max(originY, originY + contentHeight - height)
                        if (contentY > furthest)
                            contentY = furthest
                    }

                    onContentYChanged: topOffset = contentY - originY
                    onOriginYChanged: keepHeaderTop()

                    anchors.top: head.bottom
                    anchors.bottom: footer.top
                    width: parent.width
                    boundsBehavior: Flickable.StopAtBounds
                    clip: true
                    // Rows a little past either edge are kept ready, so a
                    // fast wheel does not wait on them.
                    cacheBuffer: 800
                    T.ScrollBar.vertical: ScrollBar {}
                    model: !root.model.loading && !root.emptyShown ? (root.listing.items || []) : []
                    footer: Item {
                        width: scroller.width
                        height: 26
                    }
                    delegate: Item {
                        id: item

                        required property var modelData

                        width: scroller.width
                        height: row.height

                        Loader {
                            id: row

                            // Inset as the header's column is: the view puts
                            // its delegates at the left edge.
                            x: 32
                            width: scroller.width - 64
                            sourceComponent: item.modelData.kind === "header" ? groupHeader
                                             : (item.modelData.kind === "more" ? revealRow : sourceRow)
                        }

                        Component {
                            id: groupHeader

                            Item {
                                height: 26 + Math.max(groupName.height, groupCount.height) + 10

                                AppText {
                                    id: groupName

                                    anchors.bottom: parent.bottom
                                    anchors.bottomMargin: 10
                                    width: parent.width - groupCount.width - 10
                                    elide: Text.ElideRight
                                    text: item.modelData.name
                                    color: HaloTheme.palette.textPrimary
                                    font.family: HaloTheme.sansFamily
                                    font.pixelSize: 16
                                    font.weight: Font.DemiBold
                                    textFormat: Text.PlainText
                                }

                                AppText {
                                    id: groupCount

                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    anchors.bottomMargin: 10
                                    text: String(item.modelData.count)
                                    color: HaloTheme.palette.textQuaternary
                                    font.family: HaloTheme.sansFamily
                                    font.pixelSize: 13
                                    textFormat: Text.PlainText
                                }
                            }
                        }

                        // The folded "needs downloading first" group, a dashed outline.
                        Component {
                            id: revealRow

                            Item {
                                height: 2 + 40

                                QuietButton {
                                    id: reveal

                                    y: 2
                                    width: parent.width
                                    height: 40
                                    cornerRadius: 10
                                    ink: HaloTheme.palette.textTertiary
                                    text: item.modelData.label
                                    onClicked: root.model.revealCold()

                                    Shape {
                                        anchors.fill: parent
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
                                                height: reveal.height - 1
                                                radius: 10
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        Component {
                            id: sourceRow

                            SourceRowCard {
                                readonly property string key: item.modelData.url || ""

                                source: item.modelData
                                saveState: root.saveStateFor(item.modelData)
                                expanded: root.expandedKey.length > 0 && root.expandedKey === key
                                selected: root.selectedKey.length > 0 && root.selectedKey === key
                                copied: root.copiedFrom(key)
                                onPlay: root.play(item.modelData)
                                onToggleDetails: root.toggleRow(key)
                                onSave: root.saveRequested(item.modelData, root.subject)
                                onCopy: what => root.copyFrom(item.modelData, what)
                                onFocused: root.selectedKey = key
                            }
                        }
                    }

                    header: Item {
                        width: scroller.width
                        height: list.y + list.height

                        // After the view has moved its origin for the new height.
                        onHeightChanged: scroller.headerSeen = height

                        Column {
                            id: list

                            x: 32
                            y: 2
                            width: scroller.width - 64

                            Column {
                                id: topStack

                                width: parent.width

                                // The copy saved on this device: shown whatever the
                                // add-ons answer, so it plays offline.
                                Item {
                                    visible: root.hasCopy
                                    width: parent.width
                                    height: visible ? offlineCard.height + 14 : 0

                                    Rectangle {
                                        id: offlineCard

                                        width: parent.width
                                        height: offlineColumn.height + 36
                                        radius: 10
                                        color: HaloTheme.palette.cardFill
                                        border.width: PixelAlign.grid.pixels(1)
                                        PixelAlign.enabled: true
                                        border.color: HaloTheme.palette.infoStroke

                                        Column {
                                            id: offlineColumn

                                            x: 18
                                            y: 18
                                            width: parent.width - 36

                                            Row {
                                                spacing: 8

                                                SourceStatusLine {
                                                    anchors.verticalCenter: parent.verticalCenter
                                                    kind: "instant"
                                                    label: qsTr("Saved on this device")
                                                }

                                                AppText {
                                                    anchors.verticalCenter: parent.verticalCenter
                                                    text: "·"
                                                    color: HaloTheme.palette.textQuaternary
                                                    font.family: HaloTheme.sansFamily
                                                    font.pixelSize: 14
                                                    textFormat: Text.PlainText
                                                }

                                                AppText {
                                                    anchors.verticalCenter: parent.verticalCenter
                                                    text: qsTr("Plays offline")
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
                                                    visible: (root.savedCopy.plate || "").length > 0
                                                    anchors.verticalCenter: parent.verticalCenter
                                                    plate: root.savedCopy.plate || ""
                                                    tag: root.savedCopy.tag || ""
                                                    finish: root.savedCopy.finish || "plain"
                                                    size: QualityMedal.Size.Large
                                                }

                                                SourceMetaLine {
                                                    anchors.verticalCenter: parent.verticalCenter
                                                    text: root.savedCopy.meta || ""
                                                }
                                            }

                                            Item {
                                                width: 1
                                                height: 16
                                            }

                                            // The one solid button: Text1 with the
                                            // ground's colour for ink.
                                            T.AbstractButton {
                                                id: offlineButton

                                                width: parent.width
                                                height: 44
                                                focusPolicy: Qt.TabFocus
                                                hoverEnabled: true
                                                text: qsTr("Play offline")
                                                Accessible.name: text
                                                onClicked: root.playSavedRequested(root.savedCopy.jobId)

                                                background: Rectangle {
                                                    radius: 6
                                                    color: HaloTheme.palette.textPrimary

                                                    Rectangle {
                                                        anchors.fill: parent
                                                        radius: 6
                                                        visible: offlineButton.hovered || offlineButton.down
                                                        color: Qt.rgba(0, 0, 0, 0x14 / 255)
                                                    }

                                                    FocusRing {
                                                        controlRadius: 6
                                                        visible: offlineButton.visualFocus
                                                    }
                                                }

                                                contentItem: Item {
                                                    opacity: offlineButton.down ? 0.8 : 1

                                                    Row {
                                                        anchors.centerIn: parent
                                                        spacing: 8

                                                        Icon {
                                                            anchors.verticalCenter: parent.verticalCenter
                                                            name: "playSolid"
                                                            size: 15
                                                            color: HaloTheme.palette.window
                                                        }

                                                        AppText {
                                                            anchors.verticalCenter: parent.verticalCenter
                                                            text: offlineButton.text
                                                            color: HaloTheme.palette.window
                                                            font.family: HaloTheme.sansFamily
                                                            font.pixelSize: 15
                                                            font.weight: Font.DemiBold
                                                            textFormat: Text.PlainText
                                                            PixelAlign.enabled: true
                                                            PixelAlign.baseline: true
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }

                                // Add-ons that did not answer: one frame, two palettes.
                                Item {
                                    id: banner

                                    readonly property var notice: root.model.banner
                                    readonly property bool caution: notice.kind === "caution"

                                    visible: (notice.title || "").length > 0
                                    width: parent.width
                                    height: visible ? bannerFrame.height + 14 : 0

                                    Rectangle {
                                        id: bannerFrame

                                        width: parent.width
                                        height: Math.max(bannerText.height, bannerAction.height) + 22
                                        radius: 8
                                        color: banner.caution ? HaloTheme.palette.cautionTint : HaloTheme.palette.infoFill
                                        border.width: PixelAlign.grid.pixels(1)
                                        PixelAlign.enabled: true
                                        border.color: banner.caution ? HaloTheme.palette.cautionStroke : HaloTheme.palette.infoStroke

                                        Rectangle {
                                            x: 13
                                            y: 11 + 7
                                            width: 6
                                            height: 6
                                            radius: 3
                                            color: banner.caution ? HaloTheme.palette.caution : HaloTheme.palette.accent
                                        }

                                        Column {
                                            id: bannerText

                                            x: 13 + 6 + 12
                                            y: 11
                                            width: parent.width - x - 13 - 12 - bannerAction.width

                                            AppText {
                                                width: parent.width
                                                wrapMode: Text.Wrap
                                                text: banner.notice.title || ""
                                                color: HaloTheme.palette.textPrimary
                                                font.family: HaloTheme.sansFamily
                                                font.pixelSize: 15
                                                font.weight: Font.DemiBold
                                                textFormat: Text.PlainText
                                            }

                                            AppText {
                                                width: parent.width
                                                topPadding: 3
                                                wrapMode: Text.Wrap
                                                text: banner.notice.body || ""
                                                color: HaloTheme.palette.textSecondary
                                                font.family: HaloTheme.sansFamily
                                                font.pixelSize: 14
                                                textFormat: Text.PlainText
                                            }
                                        }

                                        QuietButton {
                                            id: bannerAction

                                            visible: text.length > 0
                                            x: parent.width - 13 - width
                                            anchors.verticalCenter: parent.verticalCenter
                                            text: banner.notice.action || ""
                                            onClicked: root.retry()
                                        }
                                    }
                                }

                                // The quality pills, each with its count, and the sort behind a glyph.
                                Item {
                                    visible: !root.model.loading && !root.poolEmpty
                                    width: parent.width
                                    height: visible ? 36 + 14 : 0

                                    Row {
                                        y: 2
                                        spacing: 4
                                        Accessible.name: qsTr("Picture quality")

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
                                                hoverEnabled: true
                                                Accessible.role: Accessible.RadioButton
                                                Accessible.name: modelData
                                                Accessible.checked: on
                                                onClicked: root.setFilter(index)

                                                background: Item {
                                                    Rectangle {
                                                        anchors.fill: parent
                                                        radius: 4
                                                        visible: pill.hovered || pill.down
                                                        color: HaloTheme.palette.subtleHover
                                                    }

                                                    // Selection is the accent wash: grey on grey is hard to find.
                                                    Rectangle {
                                                        anchors.fill: parent
                                                        radius: 4
                                                        visible: pill.on
                                                        color: HaloTheme.palette.accentTint
                                                        border.width: PixelAlign.grid.pixels(1)
                                                        PixelAlign.enabled: true
                                                        border.color: HaloTheme.palette.infoStroke
                                                    }

                                                    FocusRing {
                                                        visible: pill.visualFocus
                                                    }
                                                }

                                                contentItem: Item {
                                                    opacity: pill.down ? 0.7 : 1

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
                                                            PixelAlign.enabled: true
                                                            PixelAlign.baseline: true
                                                        }

                                                        AppText {
                                                            anchors.verticalCenter: parent.verticalCenter
                                                            text: String(root.model.filterCounts[pill.index] || 0)
                                                            color: HaloTheme.palette.textQuaternary
                                                            font.family: HaloTheme.sansFamily
                                                            font.pixelSize: 12
                                                            textFormat: Text.PlainText
                                                            PixelAlign.enabled: true
                                                            PixelAlign.baseline: true
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }

                                    SheetIconButton {
                                        id: sortButton

                                        anchors.right: parent.right
                                        iconName: "sort"
                                        iconSize: 16
                                        tip: qsTr("Sort: %1").arg(root.model.sortNames[root.model.sort] || "")
                                        onClicked: sortMenu.open()

                                        Menu {
                                            id: sortMenu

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
                                                        root.setSort(index)
                                                        sortMenu.close()
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            // The rest of the column: as tall as the space left, so
                            // an empty state can sit in the middle of it.
                            Item {
                                id: body

                                width: parent.width
                                height: root.emptyShown
                                    ? Math.max(empty.height, scroller.height - 28 - topStack.height)
                                    : (root.model.loading ? resolving.height : results.height)

                                // While the add-ons are asked: cards shaped like the real ones.
                                Column {
                                    id: resolving

                                    visible: root.model.loading
                                    width: parent.width
                                    topPadding: 4

                                    AppText {
                                        width: parent.width
                                        wrapMode: Text.Wrap
                                        text: qsTr("Halo is asking every stream add-on you have installed.")
                                        color: HaloTheme.palette.textTertiary
                                        font.family: HaloTheme.sansFamily
                                        font.pixelSize: 14
                                        textFormat: Text.PlainText
                                    }

                                    Item {
                                        width: 1
                                        height: 18
                                    }

                                    Column {
                                        width: parent.width
                                        spacing: 6

                                        Repeater {
                                            model: 4

                                            SkeletonCard {}
                                        }
                                    }
                                }

                                // Nothing came back, or the filter matched nothing:
                                // both read the same way.
                                Column {
                                    id: empty

                                    visible: root.emptyShown
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: Math.min(380, parent.width)
                                    topPadding: 24
                                    bottomPadding: 40

                                    Rectangle {
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        width: 44
                                        height: 44
                                        radius: 22
                                        color: HaloTheme.palette.cardFill
                                        border.width: PixelAlign.grid.pixels(1)
                                        PixelAlign.enabled: true
                                        border.color: HaloTheme.palette.cardStroke

                                        Icon {
                                            anchors.centerIn: parent
                                            name: root.model.blocked ? "clock" : "search"
                                            size: 20
                                            color: HaloTheme.palette.textTertiary
                                        }
                                    }

                                    AppText {
                                        width: parent.width
                                        topPadding: 16
                                        horizontalAlignment: Text.AlignHCenter
                                        wrapMode: Text.Wrap
                                        text: root.model.blocked ? root.model.notice.title
                                              : root.model.unreachable ? qsTr("Nothing could be reached")
                                              : (root.poolEmpty ? qsTr("Nothing playable came back")
                                                                : qsTr("No source matches that filter"))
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
                                        text: {
                                            if (root.model.blocked)
                                                return root.model.notice.text
                                            if (root.model.unreachable) {
                                                return root.hasCopy
                                                    ? qsTr("Halo could not reach any provider. The copy saved on this device still plays without a connection.")
                                                    : qsTr("Halo could not reach any provider, and nothing for this is saved on this device. Anything you download appears here and plays without a connection.")
                                            }
                                            if (root.poolEmpty)
                                                return qsTr("Every provider answered, and none of them had a file for this. This usually clears up within a day of release.")
                                            return qsTr("Try All, or widen the quality you are willing to accept.")
                                        }
                                        color: HaloTheme.palette.textSecondary
                                        font.family: HaloTheme.sansFamily
                                        font.pixelSize: 15
                                        textFormat: Text.PlainText
                                    }

                                    Item {
                                        width: 1
                                        height: 20
                                    }

                                    // Asking again changes nothing until the plan allows it.
                                    Row {
                                        visible: !root.model.blocked
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        spacing: 8

                                        Button {
                                            kind: Button.Kind.Accent
                                            controlHeight: 34
                                            horizontalPadding: 18
                                            text: qsTr("Look again")
                                            onClicked: root.retry()
                                        }

                                        Button {
                                            controlHeight: 34
                                            horizontalPadding: 16
                                            text: qsTr("Manage source add-ons")
                                            onClicked: {
                                                root.navigator.closeSheet()
                                                root.navigator.setRoot("addons")
                                            }
                                        }
                                    }
                                }

                                // The pick and the provider groups.
                                Column {
                                    id: results

                                    visible: !root.model.loading && !root.emptyShown
                                    width: parent.width

                                    SourcePickCard {
                                        visible: root.hasPick
                                        width: parent.width
                                        height: visible ? implicitHeight : 0
                                        pick: root.pick
                                        saveState: root.saveStateFor(root.pick)
                                        expanded: root.pickExpanded
                                        selected: root.selectedKey === ""
                                        copied: root.copiedFrom(root.pick.url || "")
                                        onPlay: {
                                            root.selectedKey = ""
                                            root.play(root.pick)
                                        }
                                        onToggleDetails: root.togglePick()
                                        onSave: root.saveRequested(root.pick, root.subject)
                                        onCopy: what => root.copyFrom(root.pick, what)
                                    }
                                }
                            }
                        }
                    }
                }

                SourcesFooter {
                    id: footer

                    anchors.bottom: parent.bottom
                    width: parent.width
                    // No list was built while the plan holds it back.
                    visible: !root.model.blocked
                    height: visible ? implicitHeight : 0
                    model: root.model
                    onEditPlayback: {
                        root.navigator.closeSheet()
                        root.navigator.setRoot("settings")
                    }
                }
            }
        }
    }
}
