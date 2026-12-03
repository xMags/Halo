pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// Home: the carousel, then a shelf per source of titles (continue watching,
// recently watched, the library, then every catalog), under a header with
// a search box and the kind filter.
Item {
    id: root

    required property HomeModel model
    required property Navigator navigator
    required property SearchModel search

    /// The search box is about to hand over to Search: where it was, in window
    /// coordinates, so the Search field can glide from there.
    signal searchBoxLeaving(real x, real y, real width)
    required property Breakpoints breakpoints

    readonly property real gutter: breakpoints.gutter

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
            spacing: 28

            SectionHeader {
                width: parent.width
                title: qsTr("Home")
                gutter: root.gutter

                // Enter carries the words to Search.
                SearchBox {
                    width: 260
                    onAccepted: {
                        const words = text.trim()
                        if (words.length === 0)
                            return
                        text = ""
                        const origin = mapToItem(null, 0, 0)
                        root.searchBoxLeaving(origin.x, origin.y, width)
                        root.navigator.setRoot("search")
                        root.search.submit(words)
                    }
                }

                Segmented {
                    labels: [qsTr("All"), qsTr("Movies"), qsTr("Series")]
                    currentIndex: root.model.filter
                    onActivated: index => root.model.filter = index
                }
            }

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
                onDetailsRequested: title => root.navigator.push({ name: "detail", type: title.type, id: title.id })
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

                    width: page.width
                    height: shelf.implicitHeight

                    Shelf {
                        id: shelf

                        x: root.gutter
                        width: parent.width - root.gutter * 2
                        title: row.title
                        source: row.source
                        action: Button {
                            kind: Button.Kind.Subtle
                            visible: !row.pending && row.kind !== "recent"
                            text: qsTr("See all")
                            onClicked: {
                                if (row.kind === "library") {
                                    root.navigator.setRoot("library")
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

                        Repeater {
                            model: row.pending ? 6 : (row.kind === "continue" ? 0 : row.items)

                            PosterCard {
                                required property var modelData

                                width: root.breakpoints.posterWidth
                                title: modelData.name || ""
                                metaLine: modelData.metaLine || ""
                                poster: modelData.poster || ""
                                onClicked: root.navigator.push({ name: "detail", type: modelData.type, id: modelData.id })
                                onContextMenuRequested: (x, y, keyboard) => {
                                    const at = mapToItem(null, x, y)
                                    root.navigator.showTitleMenu(modelData, at.x, at.y, keyboard)
                                }
                            }
                        }

                        Repeater {
                            model: row.kind === "continue" ? row.items : 0

                            ContinueCard {
                                required property var modelData

                                item: modelData
                                cardWidth: root.breakpoints.continueWidth
                                onClicked: root.navigator.openSheet({ type: modelData.type, videoId: modelData.videoId, itemId: modelData.itemId, metaId: modelData.id, title: modelData.name })
                            }
                        }
                    }
                }
            }
        }
    }
}
