pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// "More like this": titles sharing this one's genre, as posters on a glass
// panel (`MoreLikeThis`). A poster lifts on hover and shows its rating.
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

    ScrollRow {
        id: row

        x: 22
        y: 20
        width: parent.width - 44
        title: qsTr("More like this")
        note: root.model.similarGenre
        ink: root.colors.ink
        noteInk: root.colors.ink50
        pagerFill: root.colors.pager
        pagerHover: root.colors.browseHover
        pagerEdge: root.colors.glassEdge

        Repeater {
            model: root.model.similar

            T.AbstractButton {
                id: card

                required property var modelData
                readonly property real rating: parseFloat(modelData.imdbRating || "")

                width: 148
                height: 222 + 10 + nameText.implicitHeight + 3 + yearText.implicitHeight + 4
                focusPolicy: Qt.TabFocus
                Accessible.name: modelData.name || ""
                onClicked: root.navigator.push({ name: "detail", type: modelData.type, id: modelData.id })

                TapHandler {
                    acceptedButtons: Qt.RightButton
                    onTapped: eventPoint => {
                        const at = card.mapToItem(null, eventPoint.position)
                        root.navigator.showTitleMenu(card.modelData, at.x, at.y, false)
                    }
                }

                contentItem: Item {
                    Item {
                        id: lift

                        width: 148
                        height: 222
                        y: card.hovered ? -3 : 0

                        Behavior on y {
                            NumberAnimation { duration: 150 }
                        }

                        RectangularShadow {
                            anchors.fill: parent
                            radius: 12
                            offset.y: 12
                            blur: 30
                            color: root.colors.liftShadow
                            opacity: card.hovered ? 1 : 0

                            Behavior on opacity {
                                NumberAnimation { duration: 150 }
                            }
                        }

                        FadeArt {
                            anchors.fill: parent
                            colors: root.colors
                            source: card.modelData.poster || ""
                            fallback: card.modelData.name || ""
                        }

                        Rectangle {
                            visible: card.rating > 0
                            x: parent.width - width - 8
                            y: 8 + (card.hovered || card.visualFocus ? 0 : -4)
                            width: ratingText.implicitWidth + 14
                            height: ratingText.implicitHeight + 6
                            radius: 6
                            color: root.colors.badge
                            opacity: card.hovered || card.visualFocus ? 1 : 0

                            Behavior on opacity {
                                NumberAnimation { duration: 150 }
                            }
                            Behavior on y {
                                NumberAnimation { duration: 150 }
                            }

                            AppText {
                                id: ratingText

                                anchors.centerIn: parent
                                text: "★ " + (card.modelData.imdbRating || "").trim()
                                color: root.colors.badgeInk
                                font.family: HaloTheme.sansFamily
                                font.pixelSize: 11
                                font.weight: Font.Medium
                                textFormat: Text.PlainText
                            }
                        }
                    }

                    AppText {
                        id: nameText

                        y: 232
                        width: parent.width
                        elide: Text.ElideRight
                        text: card.modelData.name || ""
                        color: card.hovered ? root.colors.ink : root.colors.ink78
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 14
                        textFormat: Text.PlainText

                        Behavior on color {
                            ColorAnimation { duration: 150 }
                        }
                    }

                    AppText {
                        id: yearText

                        y: nameText.y + nameText.implicitHeight + 3
                        visible: text.length > 0
                        text: card.modelData.releaseInfo || ""
                        color: root.colors.ink50
                        font.family: HaloTheme.monoFamily
                        font.pixelSize: 12
                        textFormat: Text.PlainText
                    }
                }

                background: Rectangle {
                    width: 148
                    height: 222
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
