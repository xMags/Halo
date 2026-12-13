pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// What an add-on adds, as a row of tinted chips: Catalogs, Details, Streams,
// Subtitles. Read from what its manifest declares, never its description.
Flow {
    id: root

    /// `kinds` from the add-on: "catalog", "meta", "stream", "subtitles".
    property var kinds: []

    // Each kind keeps its own hue in both themes; the inks are lighter on a
    // dark page so they keep their contrast.
    function inkOf(kind) {
        const dark = HaloTheme.dark
        switch (kind) {
        case "stream":
            return HaloTheme.palette.success
        case "catalog":
            return dark ? "#7cb8ff" : "#00539f"
        case "subtitles":
            return dark ? "#c7a6ff" : "#6b2fb3"
        default:
            return HaloTheme.palette.textSecondary
        }
    }

    function tintOf(kind) {
        const dark = HaloTheme.dark
        switch (kind) {
        case "stream":
            return HaloTheme.palette.successTint
        case "catalog":
            return dark ? Qt.rgba(124 / 255, 184 / 255, 1, 0.14) : Qt.rgba(0, 95 / 255, 184 / 255, 0.1)
        case "subtitles":
            return dark ? Qt.rgba(199 / 255, 166 / 255, 1, 0.14) : Qt.rgba(122 / 255, 75 / 255, 209 / 255, 0.12)
        default:
            return HaloTheme.palette.subtleHover
        }
    }

    function labelOf(kind) {
        switch (kind) {
        case "stream":
            return qsTr("Streams")
        case "catalog":
            return qsTr("Catalogs")
        case "meta":
            return qsTr("Details")
        case "subtitles":
            return qsTr("Subtitles")
        default:
            return ""
        }
    }

    spacing: 6

    Repeater {
        model: root.kinds

        delegate: Rectangle {
            id: chip

            required property string modelData

            width: chipText.implicitWidth + 18
            height: 22
            radius: 11
            color: root.tintOf(chip.modelData)

            Label {
                id: chipText

                anchors.centerIn: parent
                text: root.labelOf(chip.modelData)
                color: root.inkOf(chip.modelData)
                font.pixelSize: 12
                font.weight: Font.DemiBold
            }
        }
    }
}
