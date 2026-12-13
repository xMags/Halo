pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// A show's season picker and the chosen season's episodes, as one glass
// panel (`EpisodesPanel.tsx`). A season longer than a page is shown a page
// at a time behind a second picker.
Glass {
    id: root

    required property DetailPalette colors
    required property DetailModel model
    required property ContextMenu contextMenu

    signal openEpisode(string videoId)
    /// A season was chosen by hand.
    signal seasonPicked(int season)

    implicitHeight: column.implicitHeight + 42
    fill: colors.glassFill
    edge: colors.glassEdge
    shine: colors.glassShine
    shadowColor: colors.glassShadow

    function showMenu(episode, item, x, y) {
        const at = item.mapToItem(null, x, y)
        root.contextMenu.openAt(at.x, at.y, [
            { label: qsTr("Play"), icon: "play", action: () => root.openEpisode(episode.id) },
            { separator: true },
            episode.watched
                ? { label: qsTr("Mark as unwatched"), icon: "undo", action: () => root.model.markUnwatched(episode.id) }
                : { label: qsTr("Mark as watched"), icon: "check", action: () => root.model.markWatched(episode.id) },
            { label: qsTr("Mark earlier episodes as watched"), icon: "checkList", action: () => root.model.markEarlierWatched(episode.id) }
        ])
    }

    Column {
        id: column

        x: 22
        y: 20
        width: parent.width - 44

        Item {
            width: parent.width
            height: Math.max(32, pickers.height)

            Row {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 10

                AppText {
                    anchors.baseline: parent.children[1].baseline
                    text: qsTr("Episodes")
                    color: root.colors.ink
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 17
                    font.weight: Font.DemiBold
                    textFormat: Text.PlainText
                }

                AppText {
                    text: root.model.episodesNote
                    color: root.colors.ink50
                    font.family: HaloTheme.monoFamily
                    font.pixelSize: 12
                    textFormat: Text.PlainText
                }
            }

            Row {
                id: pickers

                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8

                ComboBox {
                    visible: root.model.seasons.length > 1
                    width: 148
                    labels: root.model.seasons.map(s => s === 0 ? qsTr("Specials") : qsTr("Season %1").arg(s))
                    currentIndex: Math.max(0, root.model.seasons.indexOf(root.model.season))
                    onActivated: index => {
                        const season = root.model.seasons[index]
                        root.model.showSeason(season)
                        root.seasonPicked(season)
                    }
                    Accessible.name: qsTr("Season")
                }

                ComboBox {
                    visible: root.model.episodePages.length > 1
                    width: 176
                    labels: root.model.episodePages
                    currentIndex: root.model.episodePage
                    onActivated: index => root.model.showEpisodePage(index)
                    Accessible.name: qsTr("Episodes")
                }
            }
        }

        Column {
            topPadding: 14
            width: parent.width
            spacing: 4

            Repeater {
                model: root.model.episodes

                EpisodeRow {
                    required property var modelData

                    width: column.width
                    colors: root.colors
                    episode: modelData
                    onClicked: root.openEpisode(modelData.id)
                    onMenuRequested: (x, y) => root.showMenu(modelData, this, x, y)
                }
            }
        }
    }
}
