pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The cast and crew as portrait cards on a glass panel (`CastPanel`). Where
// people lookups are offered, a card opens the person's page: by TMDB id when
// the cast entry gave one, else by name. Without them it looks the person up
// on IMDb in the browser.
Glass {
    id: root

    required property DetailPalette colors
    required property DetailModel model
    required property Navigator navigator

    implicitHeight: row.implicitHeight + 42
    fill: colors.glassFill
    edge: colors.glassEdge
    shine: colors.glassShine
    shadowColor: colors.glassShadow

    function initials(name) {
        return name.split(/\s+/).filter(part => part.length > 0).slice(0, 2)
                   .map(part => part[0].toUpperCase()).join("")
    }

    ScrollRow {
        id: row

        x: 22
        y: 20
        width: parent.width - 44
        title: qsTr("Cast and crew")
        note: root.model.credits.length === 1 ? qsTr("1 person") : qsTr("%1 people").arg(root.model.credits.length)
        ink: root.colors.ink
        noteInk: root.colors.ink50
        pagerFill: root.colors.pager
        pagerHover: root.colors.browseHover
        pagerEdge: root.colors.glassEdge

        Repeater {
            model: root.model.credits

            T.AbstractButton {
                id: card

                required property var modelData
                width: 128
                height: 160 + 10 + nameText.implicitHeight + 3 + roleText.implicitHeight
                focusPolicy: Qt.TabFocus
                Accessible.name: modelData.name
                onClicked: {
                    if (root.model.peopleAvailable)
                        root.navigator.push({ name: "person", tmdbId: card.modelData.tmdbId || 0,
                                              personName: card.modelData.name,
                                              photo: card.modelData.photo || "" })
                    else
                        Qt.openUrlExternally("https://www.imdb.com/find/?q="
                                             + encodeURIComponent(card.modelData.name.trim()) + "&s=nm")
                }

                contentItem: Item {
                    FadeArt {
                        id: art

                        width: 128
                        height: 160
                        colors: root.colors
                        source: card.modelData.photo || ""
                        fallback: root.initials(card.modelData.name)
                        fallbackSize: 30
                        zoom: card.hovered ? 1.04 : 1

                        // Says the card leaves the app before it is pressed.
                        Rectangle {
                            visible: !root.model.peopleAvailable
                            x: parent.width - width - 8
                            y: 8 + (card.hovered || card.visualFocus ? 0 : -4)
                            width: 24
                            height: 24
                            radius: 12
                            color: root.colors.badge
                            opacity: card.hovered || card.visualFocus ? 1 : 0

                            Behavior on opacity {
                                NumberAnimation { duration: 150 }
                            }
                            Behavior on y {
                                NumberAnimation { duration: 150 }
                            }

                            Icon {
                                anchors.centerIn: parent
                                name: "openInNewWindow"
                                size: 12
                                color: root.colors.badgeInk
                            }
                        }
                    }

                    AppText {
                        id: nameText

                        y: 170
                        width: parent.width
                        elide: Text.ElideRight
                        text: card.modelData.name
                        color: root.colors.ink
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 14
                        font.weight: Font.Medium
                        font.underline: card.hovered
                        textFormat: Text.PlainText
                    }

                    AppText {
                        id: roleText

                        y: nameText.y + nameText.implicitHeight + 3
                        width: parent.width
                        visible: text.length > 0
                        elide: Text.ElideRight
                        text: card.modelData.role || ""
                        color: root.colors.ink50
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 13
                        textFormat: Text.PlainText
                    }
                }

                background: Rectangle {
                    anchors.fill: parent
                    anchors.margins: -5
                    radius: 17
                    visible: card.visualFocus
                    color: "transparent"
                    border.width: PixelAlign.grid.pixels(2)
                    PixelAlign.enabled: true
                    border.color: root.colors.focus
                }
            }
        }
    }
}
