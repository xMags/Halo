import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A continue-watching card: the still (the title's backdrop, else its
// poster) with the episode tag and the time left, a progress bar along the
// bottom, then the name and the tag beneath.
T.AbstractButton {
    id: control

    required property var item
    property real cardWidth: 300

    readonly property real artHeight: Math.round(cardWidth * 9 / 16)
    readonly property string tag: item.videoId === item.id ? "" : item.videoId.replace(item.id + ":", "S").replace(":", "E")
    readonly property real progress: item.promoted || item.durationSec <= 0 ? 0 : item.positionSec / item.durationSec

    function clock(seconds) {
        const total = Math.max(0, Math.round(seconds))
        const h = Math.floor(total / 3600)
        const m = Math.floor(total % 3600 / 60)
        const s = total % 60
        const two = n => (n < 10 ? "0" : "") + n
        return h > 0 ? h + ":" + two(m) + ":" + two(s) : m + ":" + two(s)
    }

    implicitWidth: cardWidth
    implicitHeight: artHeight + 8 + 20 + 3 + 16
    hoverEnabled: true

    contentItem: Item {
        ArtImage {
            width: parent.width
            height: control.artHeight
            source: control.item.poster || ""
            label: qsTr("EPISODE STILL")
        }

        Rectangle {
            x: 10
            y: 10
            visible: control.tag.length > 0
            width: tagText.implicitWidth + 14
            height: 22
            radius: 4
            color: "#b3000000"

            MonoLabel {
                id: tagText

                anchors.centerIn: parent
                text: control.tag
                color: "#ffffff"
            }
        }

        Rectangle {
            x: parent.width - width - 10
            y: control.artHeight - height - 14
            width: leftText.implicitWidth + 14
            height: 22
            radius: 4
            color: "#b3000000"

            MonoLabel {
                id: leftText

                anchors.centerIn: parent
                text: control.item.promoted ? qsTr("UP NEXT")
                                            : qsTr("%1 LEFT").arg(control.clock(control.item.durationSec - control.item.positionSec))
                color: "#ffffff"
            }
        }

        Rectangle {
            y: control.artHeight - 3
            width: parent.width
            height: 3
            color: "#59ffffff"

            Rectangle {
                width: parent.width * control.progress
                height: parent.height
                color: HaloTheme.palette.accent
            }
        }

        Label {
            y: control.artHeight + 8
            width: parent.width
            elide: Text.ElideRight
            text: control.item.name
            font.pixelSize: 14
            font.weight: Font.DemiBold
        }

        MonoLabel {
            y: control.artHeight + 8 + 20 + 3
            width: parent.width
            elide: Text.ElideRight
            text: control.tag
        }
    }
}
