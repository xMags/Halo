import QtQuick
import Halo.App

// A title's rating: a filled star and the score, in one colour.
//   RatingLabel { rating: "7.9"; color: HaloTheme.palette.caution; pixelSize: 15 }
// The star is the icon set's, not the "★" character: the text font has no
// such glyph, and the fallback font's star is drawn without smoothing.
Row {
    id: root

    /// The score as the catalogue gives it, such as "7.9".
    property string rating
    property color color: HaloTheme.palette.textSecondary
    property real pixelSize: 15
    property int weight: Font.Normal

    spacing: Math.round(root.pixelSize * 0.3)

    Icon {
        anchors.verticalCenter: parent.verticalCenter
        name: "starFilled"
        color: root.color
        size: Math.round(root.pixelSize * 0.95)
    }

    AppText {
        anchors.verticalCenter: parent.verticalCenter
        text: root.rating.trim()
        color: root.color
        font.family: HaloTheme.sansFamily
        font.pixelSize: root.pixelSize
        font.weight: root.weight
        textFormat: Text.PlainText
    }
}
