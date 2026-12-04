import QtQuick
import Halo.App
import Halo.Ui

// The mono status line of the sign-in card, with a spinner while something
// is under way.
Row {
    id: root

    property alias text: label.text
    property bool spinner: false

    spacing: 8

    Spinner {
        anchors.verticalCenter: parent.verticalCenter
        visible: root.spinner
        size: 11
    }

    AppText {
        id: label

        anchors.verticalCenter: parent.verticalCenter
        textFormat: Text.PlainText
        color: "#9effffff"
        font.family: HaloTheme.monoFamily
        font.pixelSize: 11
        font.weight: Font.Medium
        font.letterSpacing: 1.54
    }
}
