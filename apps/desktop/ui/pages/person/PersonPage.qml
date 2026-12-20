pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A person (`Person.tsx`, person.css): a Back link; a card with the 2:3
// portrait (initials under it until it loads), what they are known for,
// their name and the biography, clamped to four lines until "Read more";
// then their films and series as a poster grid, with role chips once there
// are two roles to choose between.
Item {
    id: root

    required property PersonModel model
    required property Navigator navigator
    required property Breakpoints breakpoints

    readonly property real gutter: breakpoints.gutter
    property bool bioOpen: false

    // The page can be reached before it exists, so it also looks at where
    // the app already is.
    // The visit the person was opened for: Back to the same visit keeps
    // what is loaded and the scroll.
    property int openedEntry: -1

    function begin() {
        if (navigator.screen.name !== "person" || navigator.entry === openedEntry)
            return
        openedEntry = navigator.entry
        bioOpen = false
        // A new visit starts at the top, not where the last person was left.
        scroll.contentY = 0
        load()
    }

    // A cast entry without a TMDB id is looked up by its name.
    function load() {
        const screen = navigator.screen
        if (screen.tmdbId > 0)
            model.open(screen.tmdbId)
        else
            model.openByName(screen.personName || "", screen.photo || "")
    }

    Component.onCompleted: begin()

    // Nobody has exactly that name: IMDb's search finds them instead, and
    // this page goes.
    Connections {
        target: root.model

        function onNobodyByName(searchUrl) {
            if (root.navigator.screen.name !== "person" || root.navigator.entry !== root.openedEntry)
                return
            Qt.openUrlExternally(searchUrl)
            root.navigator.pop()
        }
    }

    Connections {
        target: root.navigator

        function onScreenChanged() {
            root.begin()
        }
    }

    function initials(name) {
        return name.split(/\s+/).filter(part => part.length > 0).slice(0, 2)
                   .map(part => part[0].toUpperCase()).join("")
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

        Column {
            id: page

            x: root.gutter
            width: scroll.width - 2 * root.gutter
            topPadding: 28
            bottomPadding: 40

            T.AbstractButton {
                id: back

                height: 28
                width: backRow.implicitWidth + 6
                focusPolicy: Qt.TabFocus
                Accessible.name: qsTr("Back")
                onClicked: root.navigator.pop()

                contentItem: Item {
                    Row {
                        id: backRow

                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 8

                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: "back"
                            size: 14
                            color: back.hovered ? HaloTheme.palette.textPrimary : HaloTheme.palette.textSecondary
                        }

                        AppText {
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Back")
                            color: back.hovered ? HaloTheme.palette.textPrimary : HaloTheme.palette.textSecondary
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 14
                            textFormat: Text.PlainText
                            PixelAlign.enabled: true
                            PixelAlign.baseline: true
                        }
                    }
                }

                background: FocusRing {
                    visible: back.visualFocus
                }
            }

            Item {
                width: 1
                height: 12
            }

            // The portrait beside who they are; both hang from the top, so an
            // opened biography grows downward.
            Rectangle {
                id: head

                readonly property bool narrow: page.width < 700

                width: parent.width
                height: narrow ? headColumn.height + 48 : Math.max(300, headText.height) + 72
                radius: 16
                color: HaloTheme.palette.cardFill
                border.width: PixelAlign.grid.pixels(1)
                PixelAlign.enabled: true
                border.color: HaloTheme.palette.cardStroke

                Grid {
                    id: headColumn

                    x: head.narrow ? 24 : 40
                    y: head.narrow ? 24 : 36
                    columns: head.narrow ? 1 : 2
                    columnSpacing: 48
                    rowSpacing: 24

                    Rectangle {
                        width: 200
                        height: 300
                        radius: 6
                        color: HaloTheme.palette.accentTint
                        border.width: PixelAlign.grid.pixels(1)
                        PixelAlign.enabled: true
                        border.color: HaloTheme.palette.cardStroke

                        AppText {
                            anchors.centerIn: parent
                            text: root.initials(root.model.name)
                            color: HaloTheme.palette.accent
                            font.family: HaloTheme.displayFamily
                            font.pixelSize: 60
                            font.weight: Font.DemiBold
                            textFormat: Text.PlainText
                        }

                        ArtImage {
                            anchors.fill: parent
                            anchors.margins: 1
                            radius: 6
                            visible: loaded
                            source: root.model.photo
                        }
                    }

                    Column {
                        id: headText

                        width: head.width - (head.narrow ? 48 : 80 + 200 + 48)
                        spacing: 12

                        AppText {
                            visible: text.length > 0
                            text: root.model.department
                            color: HaloTheme.palette.textTertiary
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 13
                            textFormat: Text.PlainText
                        }

                        AppText {
                            width: parent.width
                            wrapMode: Text.WrapAnywhere
                            text: root.model.name
                            color: HaloTheme.palette.textPrimary
                            font.family: HaloTheme.displayFamily
                            font.pixelSize: head.narrow ? 34 : 44
                            font.weight: Font.DemiBold
                            font.letterSpacing: -0.44
                            lineHeightMode: Text.FixedHeight
                            lineHeight: head.narrow ? 40 : 50
                            textFormat: Text.PlainText
                        }

                        AppText {
                            id: bio

                            width: Math.min(parent.width, 980)
                            visible: text.length > 0
                            topPadding: 6
                            wrapMode: Text.Wrap
                            maximumLineCount: root.bioOpen ? 1000 : 4
                            elide: Text.ElideRight
                            text: root.model.biography
                            color: HaloTheme.palette.textSecondary
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 15
                            lineHeightMode: Text.FixedHeight
                            lineHeight: 25
                            textFormat: Text.PlainText
                        }

                        AppText {
                            visible: bio.truncated || root.bioOpen
                            text: root.bioOpen ? qsTr("Show less") : qsTr("Read more")
                            color: HaloTheme.palette.textPrimary
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                            font.underline: true
                            textFormat: Text.PlainText
                            Accessible.role: Accessible.Button
                            Accessible.name: text

                            HoverHandler {
                                cursorShape: Qt.PointingHandCursor
                            }

                            TapHandler {
                                onTapped: root.bioOpen = !root.bioOpen
                            }
                        }
                    }
                }
            }

            Column {
                width: parent.width
                topPadding: 32
                spacing: 26

                Spinner {
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: root.model.loading
                    size: 28
                }

                Rectangle {
                    visible: root.model.partial
                    width: parent.width
                    height: partialText.implicitHeight + 16
                    radius: 6
                    color: HaloTheme.palette.cautionTint
                    border.width: PixelAlign.grid.pixels(1)
                    PixelAlign.enabled: true
                    border.color: HaloTheme.palette.cautionStroke

                    AppText {
                        id: partialText

                        x: 12
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - 24
                        wrapMode: Text.Wrap
                        text: qsTr("Still gathering this filmography. Some titles may be missing; open the page again in a moment.")
                        color: HaloTheme.palette.textSecondary
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 13
                        textFormat: Text.PlainText
                    }
                }

                Column {
                    visible: root.model.credits.length > 0
                    width: parent.width
                    spacing: 12

                    Item {
                        width: parent.width
                        height: 30

                        Row {
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 8

                            AppText {
                                anchors.verticalCenter: parent.verticalCenter
                                text: qsTr("Films and series")
                                color: HaloTheme.palette.textPrimary
                                font.family: HaloTheme.displayFamily
                                font.pixelSize: 20
                                font.weight: Font.DemiBold
                                textFormat: Text.PlainText
                            }

                            AppText {
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.verticalCenterOffset: 2
                                text: String(root.model.credits.length)
                                color: HaloTheme.palette.textTertiary
                                font.family: HaloTheme.sansFamily
                                font.pixelSize: 14
                                textFormat: Text.PlainText
                            }
                        }

                        // All and one role say the same thing: chips from two roles on.
                        Row {
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            visible: root.model.filters.length > 2
                            spacing: 6

                            Repeater {
                                model: root.model.filters

                                T.AbstractButton {
                                    id: chip

                                    required property var modelData
                                    readonly property bool on: root.model.filter === modelData.key

                                    height: 30
                                    width: chipText.implicitWidth + 28
                                    focusPolicy: Qt.TabFocus
                                    Accessible.role: Accessible.RadioButton
                                    Accessible.name: modelData.label
                                    Accessible.checked: on
                                    onClicked: root.model.setFilter(modelData.key)

                                    background: Rectangle {
                                        radius: 15
                                        color: chip.on ? HaloTheme.palette.subtleHover
                                                       : (chip.hovered ? HaloTheme.palette.tile : "transparent")

                                        FocusRing {
                                            controlRadius: 15
                                            visible: chip.visualFocus
                                        }
                                    }

                                    contentItem: AppText {
                                        id: chipText

                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                        text: chip.modelData.label
                                        color: chip.on ? HaloTheme.palette.textPrimary
                                                       : (chip.hovered ? HaloTheme.palette.textSecondary : HaloTheme.palette.textTertiary)
                                        font.family: HaloTheme.sansFamily
                                        font.pixelSize: 14
                                        textFormat: Text.PlainText
                                        PixelAlign.enabled: true
                                        PixelAlign.baseline: true
                                    }
                                }
                            }
                        }
                    }

                    // Posters across the whole row.
                    Grid {
                        id: grid

                        readonly property int fitColumns: Math.max(1, Math.floor((width + 22) / (root.breakpoints.posterWidth + 22)))
                        readonly property real cellWidth: Math.floor((width - (fitColumns - 1) * 22) / fitColumns)

                        width: parent.width
                        columns: fitColumns
                        columnSpacing: 22
                        rowSpacing: 14

                        // A credit list can run to hundreds: only the cards
                        // near the view are built, and none while the page
                        // is hidden.
                        Repeater {
                            model: root.model.credits

                            NearSlot {
                                id: creditSlot

                                required property var modelData

                                // The card's own size (PosterCard): its art in
                                // whole device pixels, then the caption.
                                readonly property real artHeight: Math.round(width * 1.5 * PixelAlign.grid.ratio) / PixelAlign.grid.ratio

                                width: grid.cellWidth
                                height: artHeight + 47
                                placeholderHeight: artHeight
                                flickable: scroll
                                nearWindow: root.nearWindow
                                live: root.visible

                                sourceComponent: PosterCard {
                                    readonly property var modelData: creditSlot.modelData

                                    width: creditSlot.width
                                    title: modelData.name
                                    metaLine: modelData.line
                                    poster: modelData.poster || ""
                                    posterFallback: (modelData.id || "").startsWith("tt") ? Artwork.metahubPoster(modelData.id) : ""
                                    placeholder: modelData.type === "series" ? "series" : "movie"
                                    look: PosterCard.Look.Raised
                                    onClicked: root.navigator.push({ name: "detail", type: modelData.type, id: modelData.id })
                                    onContextMenuRequested: (x, y, keyboard) => {
                                        const at = mapToItem(null, x, y)
                                        root.navigator.showTitleMenu(modelData, at.x, at.y, keyboard)
                                    }
                                }
                            }
                        }
                    }
                }

                AppText {
                    visible: !root.model.loading && root.model.error.length === 0 && root.model.credits.length === 0
                             && root.model.name.length > 0
                    anchors.horizontalCenter: parent.horizontalCenter
                    topPadding: 44
                    text: qsTr("No films or series to show for this person.")
                    color: HaloTheme.palette.textTertiary
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 14
                    textFormat: Text.PlainText
                }

                Column {
                    visible: root.model.error.length > 0
                    anchors.horizontalCenter: parent.horizontalCenter
                    topPadding: 56
                    spacing: 10

                    AppText {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: root.model.error
                        color: HaloTheme.palette.textTertiary
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 14
                        textFormat: Text.PlainText
                    }

                    // Back and forward keep a loaded visit as it is, so this
                    // is the way to ask again after a dropped connection.
                    Button {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: qsTr("Try again")
                        onClicked: root.load()
                    }
                }
            }
        }
    }
}
