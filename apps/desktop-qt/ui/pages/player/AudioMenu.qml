pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// The Audio menu: the file's sound tracks, then how far the sound is
// shifted against the picture.
PlayerMenu {
    id: root

    required property PlayerTracks tracks

    title: qsTr("Audio")

    Column {
        width: parent.width

        MenuHint {
            visible: root.tracks.audio.length === 0
            text: qsTr("This file reports no audio tracks yet.")
        }

        Repeater {
            model: root.tracks.audio

            MenuRow {
                required property var modelData

                width: parent.width
                title: modelData.title
                note: modelData.note
                badge: modelData.codec
                active: modelData.selected
                onClicked: root.tracks.selectAudio(modelData.id)
            }
        }

        Item {
            width: 1
            height: 10
        }

        PanelStepper {
            x: 10
            width: parent.width - 20
            title: qsTr("Delay")
            note: qsTr("50 ms steps · tap the value to reset")
            value: root.tracks.audioDelay
            onChangeRequested: seconds => root.tracks.setAudioDelay(seconds)
        }

        Item {
            width: 1
            height: 8
        }
    }
}
