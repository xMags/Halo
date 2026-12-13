import QtQuick
import Halo.App
import Halo.Ui

// A quiet line in one of the player's menus: a state, or a note.
AppText {
    leftPadding: 10
    topPadding: 4
    bottomPadding: 4
    textFormat: Text.PlainText
    color: Qt.rgba(1, 1, 1, 0.55)
    font.family: HaloTheme.sansFamily
    font.pixelSize: 12
}
