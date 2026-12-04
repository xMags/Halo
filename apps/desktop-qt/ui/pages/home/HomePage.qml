pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Window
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

            Skeleton {
                x: 0
                width: parent.width
                height: root.breakpoints.heroHeight
                visible: root.model.loading && root.model.featured.length === 0
            }

            FeaturedHero {
                width: parent.width
                visible: root.model.featured.length > 0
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
                        minimumCardWidth: row.continues ? root.breakpoints.continueWidth : root.breakpoints.posterWidth
                        // The cards' own heights (`PosterCard`, `ContinueCard`):
                        // their art, then the 47 px caption.
                        cardHeight: {
                            const ratio = (Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1)
                            return Math.round(cardWidth * (row.continues ? 9 / 16 : 1.5) * ratio) / ratio + 47
                        }
                        model: row.near ? (row.pending ? 6 : row.items) : 0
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

                        Component {
                            id: posterCard

                            PosterCard {
                                required property var modelData

                                width: shelf.cardWidth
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

                        Component {
                            id: continueCard

                            ContinueCard {
                                required property var modelData

                                item: modelData
                                cardWidth: shelf.cardWidth
                                onClicked: root.navigator.openSheet({ type: modelData.type, videoId: modelData.videoId, itemId: modelData.itemId, metaId: modelData.id, title: modelData.name })
                                onContextMenuRequested: (x, y, keyboard) => {
                                    const at = mapToItem(null, x, y)
                                    root.navigator.showTitleMenu({ type: modelData.type, id: modelData.id, name: modelData.name, poster: modelData.poster }, at.x, at.y, keyboard)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
