import QtQuick
import Halo.App
import Halo.Ui

// A source's codec, sound and size, in the sheet's small mono line.
AppText {
    color: HaloTheme.palette.textTertiary
    font.family: HaloTheme.monoFamily
    font.pixelSize: 12
    font.letterSpacing: 0.24
    elide: Text.ElideRight
    textFormat: Text.PlainText
}
