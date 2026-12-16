pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// The Speed menu: a short list of rates. mpv keeps voices at their own
// pitch at every one of them.
PlayerMenu {
    id: root

    required property MpvPlayer player

    readonly property var speeds: [
        { rate: 0.75, note: qsTr("Slower") },
        { rate: 1, note: qsTr("Normal") },
        { rate: 1.25, note: "" },
        { rate: 1.5, note: "" },
        { rate: 1.75, note: "" },
        { rate: 2, note: qsTr("Double") }
    ]

    title: qsTr("Speed")
    implicitWidth: 240

    Column {
        width: parent.width

        Repeater {
            model: root.speeds

            MenuRow {
                required property var modelData

                width: parent.width
                title: modelData.rate + "×"
                trailing: modelData.note
                active: Math.abs(root.player.speed - modelData.rate) < 0.01
                onClicked: root.player.speed = modelData.rate
            }
        }

        MenuHint {
            width: parent.width
            topPadding: 6
            bottomPadding: 8
            wrapMode: Text.WordWrap
            text: qsTr("Voices keep their natural pitch.")
        }

        // A graphics card that draws the picture wrong is something only the
        // viewer sees; the player catches a stall or a crash by itself.
        MenuRow {
            objectName: "useSoftwareDecoding"
            width: parent.width
            visible: root.player.hardwareDecoding
            title: qsTr("Use software decoding")
            note: qsTr("If the picture looks wrong")
            onClicked: root.player.useSoftwareDecoding()
        }
    }
}
