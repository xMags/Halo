pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import QtQuick.Shapes
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// Search (`Search.tsx`, search.css): no page title. The centred 56 px pill
// leads the page with quiet kind chips under it and one fixed status line;
// idle, recent searches and a legend of what the box accepts; with a query,
// the people it names, the top match, library matches and the results grid,
// laid out once the catalogs have answered (later answers only fill in). A
// pasted link or id replaces them with a card that says what Enter does.
Item {
    id: root

    required property SearchModel model
    required property AppSession session
    required property Navigator navigator
    required property Breakpoints breakpoints

    readonly property real gutter: breakpoints.gutter
    readonly property bool hasPasted: Object.keys(model.pasted).length > 0
    readonly property bool hasTop: Object.keys(model.topMatch).length > 0
                                   && (model.filter === 0 || model.topMatch.type === (model.filter === 1 ? "movie" : "series"))
    readonly property bool idle: model.idle && !hasPasted
    readonly property bool active: !model.idle && !hasPasted
    readonly property bool people: model.capabilities.people === true

    // What each pasted kind is called on its card (useLinkAction.ts).
    readonly property var kickers: ({
        imdbTitle: "IMDB LINK", imdbPerson: "IMDB LINK", tvdbNumeric: "TVDB LINK",
        tvdbSlug: "TVDB LINK", magnet: "MAGNET LINK", webLink: "VIDEO LINK", unsupported: "LINK"
    })

    function focusBox() {
        input.forceActiveFocus()
        input.selectAll()
    }

    function open(title) {
        navigator.push({ name: "detail", type: title.type, id: title.id })
    }

    function searchAgain(term) {
        suggestions.dismissed = true
        input.text = term
        root.model.submit(term)
        input.forceActiveFocus()
    }

    onVisibleChanged: if (visible) focusBox()

    /// The Home search box was at (x, y) in the window and `width` wide: the
    /// field starts there and glides into its place.
    function glideFrom(x, y, width) {
        const target = field.mapToItem(null, 0, 0)
        glideScale.xScale = Math.max(0.2, width / field.width)
        glideScale.yScale = glideScale.xScale
        glideMove.x = x - target.x
        glideMove.y = y - target.y
        glideAnimation.restart()
    }

    ParallelAnimation {
        id: glideAnimation

        NumberAnimation { target: glideMove; property: "x"; to: 0; duration: 320; easing.type: Easing.BezierSpline; easing.bezierCurve: [0.1, 0.9, 0.2, 1, 1, 1] }
        NumberAnimation { target: glideMove; property: "y"; to: 0; duration: 320; easing.type: Easing.BezierSpline; easing.bezierCurve: [0.1, 0.9, 0.2, 1, 1, 1] }
        NumberAnimation { target: glideScale; property: "xScale"; to: 1; duration: 320; easing.type: Easing.BezierSpline; easing.bezierCurve: [0.1, 0.9, 0.2, 1, 1, 1] }
        NumberAnimation { target: glideScale; property: "yScale"; to: 1; duration: 320; easing.type: Easing.BezierSpline; easing.bezierCurve: [0.1, 0.9, 0.2, 1, 1, 1] }
    }

    // A section of results: an 18 px heading with an optional count.
    component SectionTitle: Row {
        property alias text: heading.text
        property string count: ""

        spacing: 8

        AppText {
            id: heading

            color: HaloTheme.palette.textPrimary
            font.family: HaloTheme.displayFamily
            font.pixelSize: 18
            font.weight: Font.DemiBold
            textFormat: Text.PlainText
        }

        AppText {
            anchors.baseline: heading.baseline
            visible: text.length > 0
            text: parent.count
            color: HaloTheme.palette.textTertiary
            font.family: HaloTheme.sansFamily
            font.pixelSize: 14
            textFormat: Text.PlainText
        }
    }

    // Posters across the whole row: as many columns as fit, stretched.
    component PosterGrid: Grid {
        id: grid

        property var items: []
        property bool skeleton: false
        readonly property int fitColumns: Math.max(1, Math.floor((width + 22) / (root.breakpoints.posterWidth + 22)))
        readonly property real cellWidth: Math.floor((width - (fitColumns - 1) * 22) / fitColumns)

        columns: fitColumns
        columnSpacing: 22
        rowSpacing: 14

        Repeater {
            model: grid.skeleton ? 12 : 0

            PosterCardSkeleton {
                width: grid.cellWidth
            }
        }

        // Only the cards near the view are built, and none while the page
        // is hidden: results can run long and the page stays alive.
        Repeater {
            model: grid.skeleton ? [] : grid.items

            NearSlot {
                id: resultSlot

                required property var modelData

                // The card's own size (PosterCard): its art in whole device
                // pixels, then the caption.
                readonly property real artHeight: Math.round(width * 1.5 * PixelAlign.grid.ratio) / PixelAlign.grid.ratio

                width: grid.cellWidth
                height: artHeight + 47
                placeholderHeight: artHeight
                flickable: scroll
                nearWindow: root.nearWindow
                live: root.visible

                sourceComponent: PosterCard {
                    readonly property var modelData: resultSlot.modelData

                    width: resultSlot.width
                    title: modelData.name || ""
                    metaLine: modelData.releaseInfo || ""
                    poster: modelData.poster || ""
                    posterFallback: (modelData.id || "").startsWith("tt") ? Artwork.metahubPoster(modelData.id) : ""
                    placeholder: modelData.type === "series" ? "series" : "movie"
                    look: PosterCard.Look.Raised
                    onClicked: root.open(modelData)
                    onContextMenuRequested: (x, y, keyboard) => {
                        const at = mapToItem(null, x, y)
                        root.navigator.showTitleMenu(modelData, at.x, at.y, keyboard)
                    }
                }
            }
        }
    }

    // A centred state with nothing to show: a glyph, a title, a line, an action.
    component EmptyState: Column {
        id: emptyState

        property string glyph: "search"
        property string title: ""
        property string text: ""
        default property alias actions: actionSlot.data

        width: parent ? parent.width : 0
        topPadding: 56
        bottomPadding: 56
        spacing: 10

        Icon {
            anchors.horizontalCenter: parent.horizontalCenter
            name: emptyState.glyph
            size: 36
            color: HaloTheme.palette.textQuaternary
        }

        Item {
            width: 1
            height: 6
        }

        AppText {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: text.length > 0
            text: emptyState.title
            color: HaloTheme.palette.textPrimary
            font.family: HaloTheme.displayFamily
            font.pixelSize: 20
            font.weight: Font.DemiBold
            textFormat: Text.PlainText
        }

        AppText {
            anchors.horizontalCenter: parent.horizontalCenter
            text: emptyState.text
            color: HaloTheme.palette.textTertiary
            font.family: HaloTheme.sansFamily
            font.pixelSize: 14
            textFormat: Text.PlainText
        }

        Row {
            id: actionSlot

            anchors.horizontalCenter: parent.horizontalCenter
            topPadding: 6
        }
    }

    // The slot's primary action: a 38 px pill.
    component SlotButton: T.AbstractButton {
        id: slotButton

        property bool accent: true
        property bool danger: false
        property bool playGlyph: false

        implicitHeight: 38
        implicitWidth: slotRow.implicitWidth + 40
        focusPolicy: Qt.TabFocus

        background: Rectangle {
            radius: 19
            color: slotButton.accent ? HaloTheme.palette.accentFill
                                     : (slotButton.danger ? "transparent"
                                                          : (slotButton.hovered ? HaloTheme.palette.controlHover : HaloTheme.palette.controlFill))
            border.width: PixelAlign.grid.pixels(slotButton.accent ? 0 : 1)
            PixelAlign.enabled: true
            border.color: slotButton.danger ? HaloTheme.palette.critical : HaloTheme.palette.controlStroke

            FocusRing {
                controlRadius: 19
                visible: slotButton.visualFocus
            }
        }

        contentItem: Item {
            Row {
                id: slotRow

                anchors.centerIn: parent
                spacing: 8

                Icon {
                    visible: slotButton.playGlyph
                    anchors.verticalCenter: parent.verticalCenter
                    name: "play"
                    size: 14
                    color: slotButton.accent ? HaloTheme.palette.onAccent : HaloTheme.palette.textPrimary
                }

                AppText {
                    anchors.verticalCenter: parent.verticalCenter
                    text: slotButton.text
                    color: slotButton.accent ? HaloTheme.palette.onAccent
                                             : (slotButton.danger ? HaloTheme.palette.critical : HaloTheme.palette.textPrimary)
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 14
                    font.weight: slotButton.accent ? Font.DemiBold : Font.Normal
                    textFormat: Text.PlainText
                    PixelAlign.enabled: true
                    PixelAlign.baseline: true
                }
            }
        }
    }

    // "Enter", as a key cap beside the slot's button.
    component EnterHint: Rectangle {
        width: keyText.implicitWidth + 12
        height: keyText.implicitHeight + 2
        radius: 4
        color: "transparent"
        border.width: PixelAlign.grid.pixels(1)
        PixelAlign.enabled: true
        border.color: HaloTheme.palette.controlStroke

        AppText {
            id: keyText

            anchors.centerIn: parent
            text: "Enter"
            color: HaloTheme.palette.textTertiary
            font.family: HaloTheme.monoFamily
            font.pixelSize: 11
            textFormat: Text.PlainText
        }
    }

    // What counts as near the view for the cards' slots (NearSlot): moved
    // in steps of the scroll, so the slots look again only at each step.
    readonly property rect nearWindow: {
        const step = 240
        const from = Math.floor(scroll.contentY / step) * step
        return Qt.rect(scroll.contentHeight, from - scroll.height - step, 0, scroll.height * 3 + step * 2)
    }

    SmoothWheel {
        flickable: scroll
    }

    Flickable {
        id: scroll

        anchors.fill: parent
        contentWidth: width
        contentHeight: page.height
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        T.ScrollBar.vertical: ScrollBar {}

        // A click on empty space takes the focus off the field, as a click
        // outside a text box does on Windows, and so closes its suggestions.
        // Buttons, cards and the field take their own clicks first.
        TapHandler {
            onTapped: root.forceActiveFocus()
        }

        Column {
            id: page

            x: root.gutter
            width: scroll.width - 2 * root.gutter
            topPadding: 40
            bottomPadding: 40

            // The pill and the chips, drawn above the sections, so the
            // suggestions hanging from the field cover them.
            Column {
                id: head

                width: parent.width
                z: 5

                Item {
                    id: field

                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.min(560, parent.width)
                    height: 56
                    z: 1
                    transform: [
                        Scale { id: glideScale; origin.x: 0; origin.y: 0 },
                        Translate { id: glideMove }
                    ]

                    Rectangle {
                        anchors.fill: parent
                        radius: 28
                        color: input.activeFocus ? HaloTheme.palette.textFieldActiveFill
                                                 : (fieldHover.hovered ? HaloTheme.palette.controlHover : HaloTheme.palette.controlFill)
                        border.width: PixelAlign.grid.pixels(1)
                        PixelAlign.enabled: true
                        border.color: input.activeFocus ? HaloTheme.palette.cardHoverStroke : HaloTheme.palette.controlStroke
                    }

                    HoverHandler {
                        id: fieldHover

                        cursorShape: Qt.IBeamCursor
                    }

                    TapHandler {
                        onTapped: input.forceActiveFocus()
                    }

                    TextInput {
                        id: input

                        x: 28
                        width: parent.width - 28 - 88
                        height: parent.height
                        verticalAlignment: TextInput.AlignVCenter
                        clip: true
                        maximumLength: 2048
                        selectByMouse: true
                        color: HaloTheme.palette.textPrimary
                        selectionColor: HaloTheme.palette.accentFill
                        selectedTextColor: HaloTheme.palette.onAccent
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 16
                        text: root.model.text
                        Accessible.role: Accessible.EditableText
                        Accessible.name: qsTr("Search")
                        onTextChanged: {
                            suggestions.dismissed = false
                            if (text !== root.model.text)
                                root.model.text = text
                        }
                        onAccepted: {
                            suggestions.dismissed = true
                            if (root.hasPasted)
                                root.model.openPasted()
                            else
                                root.model.accept(text)
                        }
                        Keys.onEscapePressed: event => {
                            if (text.length === 0) {
                                event.accepted = false
                                return
                            }
                            text = ""
                        }

                        AppText {
                            anchors.fill: parent
                            verticalAlignment: Text.AlignVCenter
                            visible: input.text.length === 0
                            elide: Text.ElideRight
                            text: root.people ? qsTr("Search films, series and people, or paste a link")
                                              : qsTr("Search films and series, or paste a link")
                            color: HaloTheme.palette.placeholderText
                            font: input.font
                            textFormat: Text.PlainText
                        }
                    }

                    // Clear, while there is something to clear.
                    T.AbstractButton {
                        id: clearButton

                        x: parent.width - 52 - width
                        anchors.verticalCenter: parent.verticalCenter
                        width: 28
                        height: 28
                        visible: input.text.length > 0
                        focusPolicy: Qt.NoFocus
                        Accessible.name: qsTr("Clear")
                        onClicked: {
                            input.text = ""
                            input.forceActiveFocus()
                        }

                        background: Rectangle {
                            radius: 14
                            color: clearButton.hovered ? HaloTheme.palette.controlHover : HaloTheme.palette.subtleHover
                        }

                        contentItem: Item {
                            Icon {
                                anchors.centerIn: parent
                                name: "clear"
                                size: 10
                                color: HaloTheme.palette.textSecondary
                            }
                        }
                    }

                    Icon {
                        x: parent.width - 22 - width
                        anchors.verticalCenter: parent.verticalCenter
                        name: "search"
                        size: 18
                        color: HaloTheme.palette.textSecondary
                    }

                    // Past searches and found names that hold what is typed,
                    // hanging 6 px under the pill, as wide as it.
                    Item {
                        id: suggestions

                        property bool dismissed: false

                        y: parent.height + 6
                        width: parent.width
                        height: suggestionColumn.height + 12
                        visible: input.activeFocus && !dismissed && !root.hasPasted
                                 && input.text.trim().length > 0 && root.model.suggestions.length > 0

                        // Its own padding is part of it, not empty page.
                        TapHandler {}

                        RectangularShadow {
                            anchors.fill: parent
                            radius: 20
                            offset.y: 8
                            blur: 24
                            color: Qt.rgba(0, 0, 0, 0.35)
                        }

                        Rectangle {
                            anchors.fill: parent
                            radius: 20
                            color: HaloTheme.palette.flyoutSurface
                            border.width: PixelAlign.grid.pixels(1)
                            PixelAlign.enabled: true
                            border.color: HaloTheme.palette.cardStroke
                        }

                        Column {
                            id: suggestionColumn

                            y: 6
                            width: parent.width

                            Repeater {
                                model: root.model.suggestions

                                Item {
                                    id: suggestion

                                    required property string modelData

                                    width: suggestionColumn.width
                                    height: 42
                                    Accessible.role: Accessible.ListItem
                                    Accessible.name: modelData

                                    Rectangle {
                                        anchors.fill: parent
                                        color: suggestionHover.hovered ? HaloTheme.palette.tile : "transparent"
                                    }

                                    Icon {
                                        x: 22
                                        anchors.verticalCenter: parent.verticalCenter
                                        name: "search"
                                        size: 14
                                        color: HaloTheme.palette.textTertiary
                                    }

                                    AppText {
                                        x: 22 + 14 + 14
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: parent.width - x - 22
                                        elide: Text.ElideRight
                                        text: suggestion.modelData
                                        color: suggestionHover.hovered ? HaloTheme.palette.textPrimary : HaloTheme.palette.textSecondary
                                        font.family: HaloTheme.sansFamily
                                        font.pixelSize: 15
                                        textFormat: Text.PlainText
                                    }

                                    HoverHandler {
                                        id: suggestionHover
                                    }

                                    TapHandler {
                                        onTapped: root.searchAgain(suggestion.modelData)
                                    }
                                }
                            }
                        }
                    }
                }

                // The kinds, as the tabs every page uses.
                Item {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: kinds.implicitWidth
                    height: 16 + kinds.implicitHeight

                    SelectorBar {
                        id: kinds

                        y: 16
                        labels: [qsTr("All"), qsTr("Movies"), qsTr("Series")]
                        currentIndex: root.model.filter
                        onActivated: index => root.model.filter = index
                    }
                }
            }

            // One status line whenever a query is active: its text changes,
            // its height never does.
            Item {
                width: parent.width
                height: root.active ? 12 + 20 : 0
                visible: root.active

                Row {
                    y: 12
                    height: 20
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 8

                    Spinner {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: root.model.statusSpinner
                        size: 12
                    }

                    AppText {
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(implicitWidth, 720)
                        elide: Text.ElideRight
                        text: root.model.statusText
                        color: root.model.statusFailed ? HaloTheme.palette.caution : HaloTheme.palette.textTertiary
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 12
                        textFormat: Text.PlainText
                    }
                }
            }

            Column {
                id: body

                width: parent.width
                topPadding: 22
                spacing: 30

                // Recent: one centred line, the label, up to six pills, Clear.
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: root.idle && root.model.recent.length > 0
                    spacing: 10

                    AppText {
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Recent")
                        color: HaloTheme.palette.textTertiary
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 12
                        textFormat: Text.PlainText
                    }

                    Repeater {
                        model: root.model.recent.slice(0, 6)

                        Rectangle {
                            id: pill

                            required property var modelData

                            height: 30
                            width: Math.min(260, pillText.implicitWidth + 12 + 4 + 20 + 5)
                            radius: 15
                            color: "transparent"
                            border.width: PixelAlign.grid.pixels(1)
                            PixelAlign.enabled: true
                            border.color: HaloTheme.palette.cardStroke

                            AppText {
                                id: pillText

                                x: 12
                                anchors.verticalCenter: parent.verticalCenter
                                width: parent.width - 12 - 4 - 20 - 5
                                elide: Text.ElideRight
                                text: pill.modelData.term
                                color: pillHover.hovered ? HaloTheme.palette.textPrimary : HaloTheme.palette.textSecondary
                                font.family: HaloTheme.sansFamily
                                font.pixelSize: 13
                                textFormat: Text.PlainText

                                HoverHandler {
                                    id: pillHover

                                    cursorShape: Qt.PointingHandCursor
                                }

                                TapHandler {
                                    onTapped: root.searchAgain(pill.modelData.term)
                                }
                            }

                            // Removing is destructive: red.
                            T.AbstractButton {
                                id: removeButton

                                x: parent.width - width - 5
                                anchors.verticalCenter: parent.verticalCenter
                                width: 20
                                height: 20
                                Accessible.name: qsTr("Remove %1 from recent searches").arg(pill.modelData.term)
                                onClicked: root.model.removeRecent(pill.modelData.term)

                                background: Rectangle {
                                    radius: 10
                                    color: removeButton.hovered ? HaloTheme.palette.criticalTint : "transparent"
                                }

                                contentItem: Item {
                                    Icon {
                                        anchors.centerIn: parent
                                        name: "close"
                                        size: 9
                                        color: HaloTheme.palette.critical
                                    }
                                }
                            }
                        }
                    }

                    AppText {
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Clear")
                        color: HaloTheme.palette.critical
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 12
                        font.underline: clearHover.hovered
                        textFormat: Text.PlainText
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Clear recent searches")

                        HoverHandler {
                            id: clearHover

                            cursorShape: Qt.PointingHandCursor
                        }

                        TapHandler {
                            onTapped: root.model.clearRecent()
                        }
                    }
                }

                // What the box accepts, as a legend; the items do nothing.
                Column {
                    width: parent.width
                    visible: root.idle
                    topPadding: 80
                    bottomPadding: 40
                    spacing: 24

                    AppText {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: qsTr("You can search anything…")
                        color: HaloTheme.palette.textTertiary
                        font.family: HaloTheme.displayFamily
                        font.pixelSize: 18
                        textFormat: Text.PlainText
                    }

                    Row {
                        id: hints

                        readonly property var items: [
                            { glyph: "film", label: qsTr("Movies & Series") },
                            root.people ? { glyph: "person", label: qsTr("Actors, Directors & Writers") } : null,
                            { glyph: "link", label: root.model.capabilities.magnets ? qsTr("HTTP & Magnet Links") : qsTr("HTTP Links") },
                            { glyph: "imdb", label: root.model.capabilities.lookup ? qsTr("IMDb / TVDB Links") : qsTr("IMDb Links") }
                        ].filter(item => item !== null)

                        anchors.horizontalCenter: parent.horizontalCenter
                        width: Math.min(720, parent.width)
                        spacing: 12

                        Repeater {
                            model: hints.items

                            Column {
                                id: hint

                                required property var modelData

                                width: (hints.width - (hints.items.length - 1) * 12) / hints.items.length
                                topPadding: 8
                                spacing: 10

                                Icon {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    visible: hint.modelData.glyph !== "imdb"
                                    name: hint.modelData.glyph === "imdb" ? "link" : hint.modelData.glyph
                                    size: 24
                                    color: HaloTheme.palette.textTertiary
                                }

                                // No IMDb mark in Segoe Fluent Icons: the word,
                                // heavy, in a rounded frame.
                                Item {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    visible: hint.modelData.glyph === "imdb"
                                    width: imdbFrame.width
                                    height: 24

                                    Rectangle {
                                        id: imdbFrame

                                        anchors.verticalCenter: parent.verticalCenter
                                        width: imdbWord.implicitWidth + 8
                                        height: imdbWord.implicitHeight + 2
                                        radius: 4
                                        color: "transparent"
                                        border.width: PixelAlign.grid.pixels(1.5)
                                        PixelAlign.enabled: true
                                        border.color: HaloTheme.palette.textTertiary

                                        AppText {
                                            id: imdbWord

                                            anchors.centerIn: parent
                                            text: "IMDb"
                                            color: HaloTheme.palette.textTertiary
                                            font.family: HaloTheme.sansFamily
                                            font.pixelSize: 11
                                            font.weight: Font.ExtraBold
                                            font.letterSpacing: -0.2
                                            textFormat: Text.PlainText
                                        }
                                    }
                                }

                                AppText {
                                    width: parent.width
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.Wrap
                                    text: hint.modelData.label
                                    color: HaloTheme.palette.textSecondary
                                    font.family: HaloTheme.sansFamily
                                    font.pixelSize: 13
                                    textFormat: Text.PlainText
                                }
                            }
                        }
                    }

                    // Without an account people search needs the viewer's own
                    // TMDB key: say where it goes.
                    Row {
                        anchors.horizontalCenter: parent.horizontalCenter
                        visible: root.session.withoutAccount && !root.people

                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Add a free TMDB key in")
                            font.pixelSize: 13
                            color: HaloTheme.palette.textTertiary
                        }

                        LinkButton {
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Settings")
                            onClicked: root.navigator.setRoot("settings")
                        }

                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("to also find actors, directors and writers, and open TVDB links.")
                            font.pixelSize: 13
                            color: HaloTheme.palette.textTertiary
                        }
                    }
                }

                // A pasted link or id: what it is, and what Enter does.
                Rectangle {
                    id: pastedCard

                    readonly property var pasted: root.model.pasted
                    readonly property bool openable: pasted.kind === "imdbTitle" || pasted.kind === "webLink"
                                                     || (pasted.kind === "magnet" && (pasted.action || "none") !== "none")

                    visible: root.hasPasted
                    width: parent.width
                    height: Math.max(176, pastedText.implicitHeight + 44)
                    radius: 16
                    color: HaloTheme.palette.cardFill
                    border.width: PixelAlign.grid.pixels(1)
                    PixelAlign.enabled: true
                    border.color: pastedHover.hovered && openable ? HaloTheme.palette.textQuaternary : HaloTheme.palette.cardStroke

                    HoverHandler {
                        id: pastedHover

                        cursorShape: pastedCard.openable ? Qt.PointingHandCursor : Qt.ArrowCursor
                    }

                    TapHandler {
                        enabled: pastedCard.openable
                        onTapped: root.model.openPasted()
                    }

                    // The glyph tile, coloured by the card's tone.
                    Rectangle {
                        id: tile

                        x: 28
                        y: 22
                        width: 56
                        height: 56
                        radius: 14
                        color: pastedCard.pasted.tone === "warn" ? HaloTheme.palette.cautionTint
                               : (pastedCard.pasted.tone === "bad" ? HaloTheme.palette.criticalTint : HaloTheme.palette.subtleHover)
                        readonly property color ink: pastedCard.pasted.tone === "warn" ? HaloTheme.palette.caution
                                                     : (pastedCard.pasted.tone === "bad" ? HaloTheme.palette.critical
                                                        : (pastedCard.pasted.tone === "mute" ? HaloTheme.palette.textTertiary : HaloTheme.palette.textSecondary))

                        Icon {
                            anchors.centerIn: parent
                            visible: pastedCard.pasted.kind !== "magnet"
                            name: (pastedCard.pasted.kind || "").startsWith("imdb") || (pastedCard.pasted.kind || "").startsWith("tvdb") ? "idCard" : "link"
                            size: 24
                            color: tile.ink
                        }

                        // A magnet, drawn: Segoe Fluent Icons has none.
                        Shape {
                            anchors.centerIn: parent
                            width: 24
                            height: 24
                            visible: pastedCard.pasted.kind === "magnet"
                            preferredRendererType: Shape.CurveRenderer

                            ShapePath {
                                strokeColor: tile.ink
                                strokeWidth: 1.6
                                fillColor: "transparent"
                                capStyle: ShapePath.RoundCap
                                joinStyle: ShapePath.RoundJoin
                                PathSvg {
                                    path: "M6,4 H10 V12 A2,2 0 0 0 14,12 V4 H18 V12 A6,6 0 0 1 6,12 Z M6,8 H10 M14,8 H18"
                                }
                            }
                        }
                    }

                    Column {
                        id: pastedText

                        x: tile.x + tile.width + 22
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - x - 28
                        spacing: 8

                        AppText {
                            text: root.kickers[pastedCard.pasted.kind] || ""
                            color: HaloTheme.palette.textTertiary
                            font.family: HaloTheme.monoFamily
                            font.pixelSize: 12
                            font.letterSpacing: 1.44
                            textFormat: Text.PlainText
                        }

                        AppText {
                            width: parent.width
                            wrapMode: Text.WrapAnywhere
                            maximumLineCount: 2
                            elide: Text.ElideRight
                            text: pastedCard.pasted.title || ""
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
                            width: Math.min(parent.width, 500)
                            visible: text.length > 0
                            wrapMode: Text.WrapAnywhere
                            text: pastedCard.pasted.message || ""
                            color: HaloTheme.palette.textTertiary
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 13
                            textFormat: Text.PlainText
                        }

                        Row {
                            visible: pastedCard.openable
                            topPadding: 8
                            spacing: 10

                            SlotButton {
                                accent: pastedCard.pasted.action !== "cancel"
                                danger: pastedCard.pasted.action === "cancel"
                                playGlyph: pastedCard.pasted.kind === "webLink"
                                text: pastedCard.pasted.kind === "webLink" ? qsTr("Play")
                                      : (pastedCard.pasted.kind === "magnet" ? pastedCard.pasted.actionLabel : qsTr("Open title"))
                                onClicked: root.model.openPasted()
                            }

                            EnterHint {
                                anchors.verticalCenter: parent.verticalCenter
                                visible: pastedCard.pasted.action !== "cancel"
                            }
                        }
                    }
                }

                // Everything a query shows, dimmed as one while the next
                // query's answers are awaited.
                Column {
                    width: parent.width
                    visible: root.active
                    spacing: 26
                    opacity: root.model.stale ? 0.45 : 1

                    Behavior on opacity {
                        NumberAnimation {
                            duration: 120
                        }
                    }

                    // People the words name, at the poster's width.
                    Column {
                        width: parent.width
                        visible: root.model.people.length > 0
                        spacing: 12

                        SectionTitle {
                            text: qsTr("People")
                        }

                        Row {
                            spacing: 22

                            Repeater {
                                model: root.model.people

                                PosterCard {
                                    required property var modelData

                                    width: root.breakpoints.posterWidth
                                    title: modelData.name || ""
                                    metaLine: modelData.knownFor || ""
                                    poster: modelData.photo || ""
                                    placeholder: "person"
                                    look: PosterCard.Look.Raised
                                    onClicked: if (modelData.tmdbId > 0) root.navigator.push({ name: "person", tmdbId: modelData.tmdbId })
                                }
                            }
                        }
                    }

                    // The best match, once, in its own frame.
                    Rectangle {
                        visible: root.hasTop
                        width: parent.width
                        height: visible ? Math.max(176, topText.implicitHeight + 44) : 0
                        radius: 16
                        color: HaloTheme.palette.cardFill
                        border.width: PixelAlign.grid.pixels(1)
                        PixelAlign.enabled: true
                        border.color: topHover.hovered ? HaloTheme.palette.textQuaternary : HaloTheme.palette.cardStroke

                        Behavior on border.color {
                            ColorAnimation {
                                duration: 120
                            }
                        }

                        HoverHandler {
                            id: topHover

                            cursorShape: Qt.PointingHandCursor
                        }

                        TapHandler {
                            onTapped: root.open(root.model.topMatch)
                        }

                        TapHandler {
                            acceptedButtons: Qt.RightButton
                            onTapped: eventPoint => {
                                const at = parent.mapToItem(null, eventPoint.position)
                                root.navigator.showTitleMenu(root.model.topMatch, at.x, at.y, false)
                            }
                        }

                        ArtImage {
                            id: topPoster

                            x: 28
                            anchors.verticalCenter: parent.verticalCenter
                            width: root.width > 700 ? 100 : 76
                            height: root.width > 700 ? 150 : 114
                            radius: 6
                            source: root.model.topMatch.poster || ""
                            fallback: (root.model.topMatch.id || "").startsWith("tt") ? Artwork.metahubPoster(root.model.topMatch.id) : ""
                            placeholder: root.model.topMatch.type === "series" ? "series" : "movie"

                            Rectangle {
                                anchors.fill: parent
                                radius: 6
                                color: "transparent"
                                border.width: PixelAlign.grid.pixels(1)
                                PixelAlign.enabled: true
                                border.color: HaloTheme.palette.cardStroke
                            }
                        }

                        Column {
                            id: topText

                            readonly property real rating: parseFloat(root.model.topMatch.imdbRating || "")

                            x: topPoster.x + topPoster.width + 22
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - x - 28
                            spacing: 8

                            AppText {
                                text: qsTr("TOP MATCH")
                                color: HaloTheme.palette.textTertiary
                                font.family: HaloTheme.monoFamily
                                font.pixelSize: 12
                                font.letterSpacing: 1.44
                                textFormat: Text.PlainText
                            }

                            AppText {
                                width: parent.width
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                                text: root.model.topMatch.name || ""
                                color: HaloTheme.palette.textPrimary
                                font.family: HaloTheme.displayFamily
                                font.pixelSize: 24
                                font.weight: Font.DemiBold
                                font.letterSpacing: -0.24
                                lineHeightMode: Text.FixedHeight
                                lineHeight: 29
                                textFormat: Text.PlainText
                            }

                            Row {
                                spacing: 10

                                AppText {
                                    anchors.verticalCenter: parent.verticalCenter
                                    visible: topText.rating > 0
                                    text: "★ " + (root.model.topMatch.imdbRating || "").trim()
                                    color: HaloTheme.palette.caution
                                    font.family: HaloTheme.sansFamily
                                    font.pixelSize: 13
                                    textFormat: Text.PlainText
                                }

                                AppText {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: root.model.topMatch.type === "series" ? "SERIES" : "MOVIE"
                                    color: HaloTheme.palette.textSecondary
                                    font.family: HaloTheme.monoFamily
                                    font.pixelSize: 12
                                    font.letterSpacing: 0.48
                                    textFormat: Text.PlainText
                                }

                                AppText {
                                    anchors.verticalCenter: parent.verticalCenter
                                    visible: text.length > 0
                                    text: root.model.topMatch.releaseInfo || ""
                                    color: HaloTheme.palette.textSecondary
                                    font.family: HaloTheme.sansFamily
                                    font.pixelSize: 13
                                    textFormat: Text.PlainText
                                }
                            }

                            AppText {
                                width: Math.min(parent.width, 500)
                                visible: text.length > 0
                                wrapMode: Text.Wrap
                                maximumLineCount: 3
                                elide: Text.ElideRight
                                lineHeightMode: Text.FixedHeight
                                lineHeight: 20
                                text: root.model.topMatch.description || ""
                                color: HaloTheme.palette.textSecondary
                                font.family: HaloTheme.sansFamily
                                font.pixelSize: 14
                                textFormat: Text.PlainText
                            }

                            Row {
                                topPadding: 8
                                spacing: 10

                                SlotButton {
                                    text: qsTr("Open title")
                                    onClicked: root.open(root.model.topMatch)
                                }

                                EnterHint {
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                            }
                        }
                    }

                    // The slot, while the top match is not known yet.
                    Rectangle {
                        visible: root.model.skeleton
                        width: parent.width
                        height: 176
                        radius: 16
                        color: HaloTheme.palette.subtleHover
                    }

                    Column {
                        width: parent.width
                        visible: root.model.library.length > 0
                        spacing: 12

                        SectionTitle {
                            text: qsTr("In your library")
                        }

                        PosterGrid {
                            width: parent.width
                            items: root.model.library
                        }
                    }

                    Column {
                        width: parent.width
                        visible: root.model.results.length > 0 || root.model.skeleton
                        spacing: 12

                        SectionTitle {
                            text: qsTr("Results")
                            count: root.model.skeleton ? "" : String(root.model.results.length)
                        }

                        PosterGrid {
                            width: parent.width
                            skeleton: root.model.skeleton
                            items: root.model.results
                        }
                    }
                }

                EmptyState {
                    visible: root.active && root.model.filteredEmpty
                    glyph: "filter"
                    text: root.model.filter === 1 ? qsTr("No movies match “%1”.").arg(root.model.text.trim())
                                                  : qsTr("No series match “%1”.").arg(root.model.text.trim())

                    LinkButton {
                        text: qsTr("Show all results")
                        onClicked: root.model.filter = 0
                    }
                }

                EmptyState {
                    visible: root.active && root.model.nothingFound
                    glyph: "search"
                    title: qsTr("No matching titles")
                    text: qsTr("Check the spelling, or try fewer words.")
                }

                EmptyState {
                    visible: root.active && root.model.addonsUnreachable
                    glyph: "networkOff"
                    title: qsTr("Search could not reach your add-ons")
                    text: qsTr("Check your connection and try again.")

                    SlotButton {
                        accent: false
                        text: qsTr("Try again")
                        onClicked: root.model.retry()
                    }
                }

                EmptyState {
                    visible: root.active && root.model.noAddons
                    glyph: "plugin"
                    title: qsTr("None of your add-ons can search")
                    text: qsTr("Add one that can, such as Cinemeta, in Settings.")

                    SlotButton {
                        accent: false
                        text: qsTr("Open Settings")
                        onClicked: root.navigator.setRoot("settings")
                    }
                }
            }
        }
    }
}
