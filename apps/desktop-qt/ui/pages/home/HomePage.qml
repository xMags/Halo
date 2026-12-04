pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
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
    required property LibraryModel library

    /// The search box is about to hand over to Search: where it was, in window
    /// coordinates, so the Search field can glide from there.
    signal searchBoxLeaving(real x, real y, real width)
    /// Search was asked for from the header: it opens with its field focused.
    signal searchRequested()
    required property Breakpoints breakpoints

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
            spacing: 28

            SectionHeader {
                width: parent.width
                title: qsTr("Home")
                gutter: root.gutter

                // Looks like a search box, but is a button: it opens Search,
                // whose field takes the caret, and glides into that field.
                T.AbstractButton {
                    id: searchButton

                    width: 300
                    height: 32
                    focusPolicy: Qt.TabFocus
                    Accessible.name: qsTr("Search")
                    onClicked: {
                        const origin = mapToItem(null, 0, 0)
                        root.searchBoxLeaving(origin.x, origin.y, width)
                        root.navigator.setRoot("search")
                        root.searchRequested()
                    }

                    background: Rectangle {
                        radius: 6
                        color: searchButton.hovered ? HaloTheme.palette.controlHover : HaloTheme.palette.controlFill
                        border.width: PixelAlign.pixels(1)
                        PixelAlign.enabled: true
                        border.color: HaloTheme.palette.controlStroke

                        FocusRing {
                            controlRadius: 6
                            visible: searchButton.visualFocus
                        }
                    }

                    contentItem: Item {
                        AppText {
                            x: 11
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - 11 - 8 - 14 - 10
                            elide: Text.ElideRight
                            text: qsTr("Search movies and series")
                            color: HaloTheme.palette.textTertiary
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 15
                            textFormat: Text.PlainText
                        }

                        Icon {
                            anchors.right: parent.right
                            anchors.rightMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            name: "search"
                            size: 14
                            color: HaloTheme.palette.textSecondary
                        }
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
                library: root.library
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
                        source: row.source
                        minimumCardWidth: row.continues ? root.breakpoints.continueWidth : root.breakpoints.posterWidth
                        // The cards' own heights (`PosterCard`, `ContinueCard`):
                        // their art, then the 47 px caption.
                        cardHeight: (row.continues ? Math.round(cardWidth * 9 / 16) : Math.round(cardWidth * 1.5)) + 47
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
