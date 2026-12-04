import QtQuick
import Halo.App

// A section kicker: bold mono capitals, widely tracked.
AppText {
    /// Draws it in the accent instead of the tertiary ink.
    property bool accent: false

    color: accent ? HaloTheme.palette.accent : HaloTheme.palette.textTertiary
    font.family: HaloTheme.monoFamily
    font.pixelSize: 12
    font.bold: true
    font.letterSpacing: 1.92
    font.capitalization: Font.AllUppercase
    textFormat: Text.PlainText
}
