import QtQuick
import Halo.App
import Halo.Ui

// How soon a source starts, as the sources sheet writes it: a 6 px dot and
// its words, green when it plays at once, amber while it caches, grey when
// it has to download first.
Row {
    id: root

    /// `instant`, `caching` or `cold`.
    property string kind: "cold"
    property string label: ""

    readonly property color tone: kind === "instant" ? HaloTheme.palette.success
                                  : (kind === "caching" ? HaloTheme.palette.caution : HaloTheme.palette.textQuaternary)

    spacing: 8

    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        width: 6
        height: 6
        radius: 3
        color: root.tone
    }

    AppText {
        anchors.verticalCenter: parent.verticalCenter
        text: root.label
        color: root.kind === "cold" ? HaloTheme.palette.textTertiary : root.tone
        font.family: HaloTheme.sansFamily
        font.pixelSize: 14
        textFormat: Text.PlainText
    }
}
