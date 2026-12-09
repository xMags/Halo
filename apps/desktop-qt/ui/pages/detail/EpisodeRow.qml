import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// One episode (`.ep-row`): a 152 x 86 still with a play circle on hover and
// the progress under it, the tag, a watched tick and the name over two
// lines of overview, and the time left or runtime with the air date at the
// right. No plate: only a hover wash, and a faint ring on the one in progress.
T.AbstractButton {
    id: root

    required property DetailPalette colors
    required property var episode

    /// Right click or the menu key, at a point in this row.
    signal menuRequested(real x, real y)

    readonly property bool inProgress: episode.fraction > 0 && episode.fraction < 1

    implicitHeight: Math.max(86, words.implicitHeight) + 20
    focusPolicy: Qt.TabFocus
    Accessible.name: (episode.tag || "") + " " + (episode.title || "")

    Keys.onMenuPressed: root.menuRequested(root.width / 2, root.height / 2)

    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: eventPoint => root.menuRequested(eventPoint.position.x, eventPoint.position.y)
    }

    background: Rectangle {
        radius: 12
        color: root.hovered ? root.colors.hover : (root.episode.current ? root.colors.current : "transparent")
        border.width: PixelAlign.grid.pixels(root.episode.current ? 1 : 0)
        PixelAlign.enabled: true
        border.color: root.colors.glassEdge

        Behavior on color {
            ColorAnimation { duration: 120 }
        }

        Rectangle {
            anchors.fill: parent
            anchors.margins: -5
            radius: 17
            visible: root.visualFocus
            color: "transparent"
            border.width: PixelAlign.grid.pixels(2)
            PixelAlign.enabled: true
            border.color: root.colors.focus
        }
    }

    contentItem: Item {
        ArtImage {
            id: still

            x: 10
            y: (parent.height - height) / 2
            width: 152
            height: 86
            radius: 8
            source: root.episode.thumbnail || ""
            label: "STILL"

            // A play circle comes in on hover.
            Rectangle {
                anchors.centerIn: parent
                width: 34
                height: 34
                radius: 17
                color: root.colors.playCircle
                opacity: root.hovered ? 1 : 0
                scale: root.hovered ? 1 : 0.9

                Behavior on opacity {
                    NumberAnimation { duration: 150 }
                }
                Behavior on scale {
                    NumberAnimation { duration: 150 }
                }

                Icon {
                    anchors.centerIn: parent
                    name: "play"
                    size: 14
                    color: root.colors.badgeInk
                }
            }

            Rectangle {
                visible: root.episode.fraction > 0
                anchors.bottom: parent.bottom
                width: parent.width
                height: 3
                color: Qt.rgba(1, 1, 1, 0.25)

                Rectangle {
                    width: parent.width * Math.min(1, root.episode.fraction)
                    height: parent.height
                    color: HaloTheme.palette.accent
                }
            }
        }

        Column {
            id: words

            x: still.x + still.width + 16
            y: (parent.height - height) / 2
            width: right.x - x - 16
            spacing: 4

            Row {
                width: parent.width
                spacing: 8

                AppText {
                    id: tag

                    anchors.verticalCenter: parent.verticalCenter
                    text: root.episode.tag || qsTr("E%1").arg(root.episode.number)
                    color: root.episode.current || root.inProgress ? HaloTheme.palette.accent : root.colors.ink50
                    font.family: HaloTheme.monoFamily
                    font.pixelSize: 12
                    textFormat: Text.PlainText
                }

                Icon {
                    visible: root.episode.watched === true
                    anchors.verticalCenter: parent.verticalCenter
                    name: "check"
                    size: 13
                    color: HaloTheme.palette.success
                    Accessible.name: qsTr("Watched")
                }

                AppText {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - tag.width - 8 - (root.episode.watched === true ? 21 : 0)
                    elide: Text.ElideRight
                    text: root.episode.title || root.episode.id
                    color: root.colors.ink
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    textFormat: Text.PlainText
                }
            }

            AppText {
                visible: text.length > 0
                width: parent.width
                text: root.episode.overview || ""
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                // CSS line-height 1.45, which multiplies the size, not the font's own spacing.
                lineHeightMode: Text.FixedHeight
                lineHeight: Math.round(font.pixelSize * 1.45)
                color: root.colors.ink55
                font.family: HaloTheme.sansFamily
                font.pixelSize: 13
                textFormat: Text.PlainText
            }
        }

        Column {
            id: right

            x: parent.width - width - 10
            y: (parent.height - height) / 2
            spacing: 4

            AppText {
                anchors.right: parent.right
                visible: text.length > 0
                text: root.episode.length || ""
                color: root.colors.ink50
                font.family: HaloTheme.monoFamily
                font.pixelSize: 12
                textFormat: Text.PlainText
            }

            AppText {
                anchors.right: parent.right
                visible: text.length > 0
                text: root.episode.airDate || ""
                color: root.colors.ink50
                font.family: HaloTheme.monoFamily
                font.pixelSize: 12
                textFormat: Text.PlainText
            }
        }
    }
}
