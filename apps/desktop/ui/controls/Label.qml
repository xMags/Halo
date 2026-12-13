import QtQuick
import Halo.App

// Body text in the theme's face and primary ink: 15 px unless told otherwise.
AppText {
    color: HaloTheme.palette.textPrimary
    font.family: HaloTheme.sansFamily
    font.pixelSize: 15
    textFormat: Text.PlainText
}
