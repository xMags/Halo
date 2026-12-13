pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// Home: the carousel, then a shelf per source of titles (continue
// watching, recently watched, the library, then every catalog). No header:
// the rail already says where you are and holds Search.
Item {
    id: root

    required property HomeModel model
    required property Navigator navigator
    required property SearchModel search
    required property LibraryModel library

    required property Breakpoints breakpoints
    required property HeroLogoJudge heroLogo

    readonly property real gutter: breakpoints.gutter
    /// The scrollbar is being dragged and has moved the page.
    property bool scrubbing: false
    /// The page fills from the top down: the carousel, then each shelf in
    /// turn once the one above it has revealed (or held things up long
    /// enough). Shelves at or past this index wait.
    property int releasedRows: 0
    /// The carousel is in, or there is none, or it has held the shelves back
    /// long enough.
    readonly property bool heroReleased: hero.ready || heroGate.expired
                                         || (!root.model.loading && root.model.featured.length === 0)

    Timer {
        id: heroGate

        property bool expired: false

        interval: 1500
        running: !hero.ready
        onTriggered: expired = true
    }

    SmoothWheel {
        flickable: scroller
    }

    Flickable {
        id: scroller

        anchors.fill: parent
        contentWidth: width
        contentHeight: page.height + 48
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        T.ScrollBar.vertical: ScrollBar {
            id: scrollBar

            onPressedChanged: if (!pressed) root.scrubbing = false
        }

        // A drag of the scrollbar crosses rows faster than their cards are
        // built, so the rows show their skeletons until it lets go.
        onContentYChanged: if (scrollBar.pressed) root.scrubbing = true

        Column {
            id: page

            width: scroller.width
            topPadding: root.gutter
            spacing: 36

            Label {
                x: root.gutter
                width: parent.width - root.gutter * 2
                visible: root.model.note.length > 0
                wrapMode: Text.Wrap
                text: root.model.note
                color: HaloTheme.palette.textSecondary
            }

            // The carousel and its skeleton share one place: the skeleton
            // until the first slide's picture and logo are in, then the
            // carousel fades in over it.
            Item {
                width: parent.width
                height: root.breakpoints.heroHeight
                visible: root.model.featured.length > 0 || (root.model.loading && !root.heroReleased)

                HeroSkeleton {
                    anchors.fill: parent
                    gutter: root.gutter
                    visible: opacity > 0
                    opacity: hero.ready ? 0 : 1

                    Behavior on opacity {
                        NumberAnimation {
                            duration: 320
                            easing.type: Easing.OutCubic
                        }
                    }
                }

                FeaturedHero {
                    id: hero

                    width: parent.width
                    opacity: ready ? 1 : 0
                    Behavior on opacity {
                        NumberAnimation {
                            duration: 320
                            easing.type: Easing.OutCubic
                        }
                    }
                    titles: root.model.featured
                    gutter: root.gutter
                    heroHeight: root.breakpoints.heroHeight
                    titleSize: root.breakpoints.heroTitleSize
                    library: root.library
                    heroLogo: root.heroLogo
                    onDetailsRequested: title => root.navigator.push({ name: "detail", type: title.type, id: title.id })
                    // A series, or a film its card cannot play, opens its page.
                    onPlayRequested: title => {
                        const subject = root.model.playSubject(title)
                        if (subject.videoId === undefined)
                            root.navigator.push({ name: "detail", type: title.type, id: title.id })
                        else
                            root.navigator.openSheet(subject)
                    }
                    onMenuRequested: (title, x, y) => root.navigator.showTitleMenu(title, x, y, false)
                }
            }

            Repeater {
                model: root.model

                Item {
                    id: row

                    required property string kind
                    required property string title
                    required property string source
                    required property var items
                    required property bool pending
                    required property var all
                    required property var more
                    required property int index

                    // Continue-watching cards; while pending, the row shows poster skeletons.
                    readonly property bool continues: kind === "continue" && !pending
                    // Cards exist only while the row is within a screen of the
                    // view: every card alive holds its decoded poster and its
                    // layers, and a home page can list a thousand titles.
                    readonly property bool near: y + height >= scroller.contentY - scroller.height
                                                 && y <= scroller.contentY + scroller.height * 2
                    // Where the strip was when its cards were released.
                    property real keptX: 0

                    onNearChanged: {
                        if (!near) {
                            keptX = shelf.contentX
                            return
                        }
                        Qt.callLater(() => { shelf.contentX = row.keptX })
                    }

                    width: page.width
                    height: shelf.implicitHeight

                    Shelf {
                        id: shelf

                        x: root.gutter
                        width: parent.width - root.gutter * 2
                        title: row.title
                        // The title says enough; the add-on and count lines
                        // stay off Home.
                        source: ""
                        pending: row.pending
                        veiled: root.scrubbing
                        skeletonAspect: row.kind === "continue" ? 9 / 16 : 1.5
                        canReveal: root.heroReleased && root.releasedRows >= row.index
                        onReleasedChanged: if (released) root.releasedRows = Math.max(root.releasedRows, row.index + 1)
                        minimumCardWidth: row.continues ? root.breakpoints.continueWidth : root.breakpoints.posterWidth
                        // The cards' own heights (`PosterCard`, `ContinueCard`):
                        // their art, then the 47 px caption.
                        cardHeight: {
                            const ratio = PixelAlign.grid.ratio
                            return Math.round(cardWidth * (row.continues ? 9 / 16 : 1.5) * ratio) / ratio + 47
                        }
                        model: row.near && !row.pending ? row.items : 0
                        delegate: row.continues ? continueCard : posterCard
                        action: LinkButton {
                            visible: !row.pending
                            text: qsTr("See all")
                            onClicked: {
                                if (row.kind === "library") {
                                    root.navigator.setRoot("library")
                                    return
                                }
                                if (row.kind === "recent") {
                                    root.navigator.setRoot("history")
                                    return
                                }
                                const all = row.kind === "catalog" ? row.all : row.items
                                root.navigator.push({
                                    name: "catalog",
                                    title: row.title,
                                    source: row.kind === "catalog" ? row.source : "",
                                    items: all.map(item => ({ meta: item })),
                                    more: row.more
                                })
                            }
                        }

                        // Each card is built in a slot of its own size, a
                        // few at a time over the frames that follow (the
                        // window's incubation budget), not all of a row's at
                        // once: a fast scroll brings a row near every few
                        // frames, and building its cards in one frame held
                        // that frame up for tens of milliseconds. The shelf
                        // shows its skeleton until the cards' art is in.
                        Component {
                            id: posterCard

                            Loader {
                                id: posterSlot

                                required property var modelData
                                required property int index

                                width: shelf.cardWidth
                                height: shelf.cardHeight
                                asynchronous: true

                                // The skeleton's art, still, while the card is
                                // built: a row scrolled back into view before
                                // its cards are in shows no holes.
                                Rectangle {
                                    width: parent.width
                                    height: Math.round(parent.width * shelf.skeletonAspect)
                                    visible: posterSlot.status !== Loader.Ready
                                    radius: shelf.skeletonRadius
                                    color: HaloTheme.palette.subtleHover
                                    opacity: 0.45
                                }

                                sourceComponent: PosterCard {
                                    readonly property var modelData: posterSlot.modelData

                                    width: posterSlot.width
                                    onArtSettledChanged: if (artSettled) shelf.noteSettled(posterSlot.index)
                                    // The shelf fades its cards in together the first time.
                                    artFadeIn: shelf.revealed
                                    Component.onCompleted: if (artSettled) shelf.noteSettled(posterSlot.index)
                                    title: modelData.name || ""
                                    metaLine: modelData.metaLine || ""
                                    poster: modelData.poster || ""
                                    // Stremio's poster for an IMDb title, when the
                                    // add-on's own link is dead or mangled.
                                    posterFallback: Artwork.metahubPoster(modelData.id || "")
                                    look: PosterCard.Look.Raised
                                    placeholder: modelData.type === "series" ? "series" : "movie"
                                    onClicked: root.navigator.push({ name: "detail", type: modelData.type, id: modelData.id })
                                    onContextMenuRequested: (x, y, keyboard) => {
                                        const at = mapToItem(null, x, y)
                                        root.navigator.showTitleMenu(modelData, at.x, at.y, keyboard)
                                    }
                                }
                            }
                        }

                        Component {
                            id: continueCard

                            Loader {
                                id: continueSlot

                                required property var modelData
                                required property int index

                                width: shelf.cardWidth
                                height: shelf.cardHeight
                                asynchronous: true

                                // The skeleton's art, still, while the card is
                                // built: a row scrolled back into view before
                                // its cards are in shows no holes.
                                Rectangle {
                                    width: parent.width
                                    height: Math.round(parent.width * shelf.skeletonAspect)
                                    visible: continueSlot.status !== Loader.Ready
                                    radius: shelf.skeletonRadius
                                    color: HaloTheme.palette.subtleHover
                                    opacity: 0.45
                                }

                                sourceComponent: ContinueCard {
                                    readonly property var modelData: continueSlot.modelData

                                    onArtSettledChanged: if (artSettled) shelf.noteSettled(continueSlot.index)
                                    // The shelf fades its cards in together the first time.
                                    artFadeIn: shelf.revealed
                                    Component.onCompleted: if (artSettled) shelf.noteSettled(continueSlot.index)

                                    item: modelData
                                    cardWidth: shelf.cardWidth
                                    onClicked: root.navigator.openSheet({ type: modelData.type, videoId: modelData.videoId, itemId: modelData.itemId, metaId: modelData.id, title: modelData.name })
                                    onContextMenuRequested: (x, y, keyboard) => {
                                        const at = mapToItem(null, x, y)
                                        root.navigator.showTitleMenu({ type: modelData.type, id: modelData.id, name: modelData.name, poster: modelData.poster, continueItemId: modelData.itemId }, at.x, at.y, keyboard)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
