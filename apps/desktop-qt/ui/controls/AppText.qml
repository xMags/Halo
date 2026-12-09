import QtQuick

// The app's text item. Text up to 19 px is drawn by Windows' own rasteriser,
// hinted to the pixel grid, the sharpest at a fractional scale such as 125%.
// Qt Quick asks it for ClearType only for unstyled text; any other style
// makes it ask for grayscale glyphs, so the text is "raised" with an
// invisible style colour: crisp grey edges, as WinUI draws text, without
// ClearType's coloured fringes. Text from 20 px up is drawn from its
// outlines, smooth in both directions. A text that sets its own style keeps
// grayscale only while that style is not Text.Normal.
Text {
    /// The size asked for, in pixels: a size in points is 4/3 px (Qt counts
    /// 96 logical dots per inch).
    readonly property real requestedPixelSize: font.pixelSize > 0 ? font.pixelSize : font.pointSize * 4 / 3
    readonly property bool drawsOutlines: requestedPixelSize >= 20

    renderType: drawsOutlines ? Text.CurveRendering : Text.NativeRendering
    style: Text.Raised
    styleColor: "transparent"
    font.hintingPreference: Font.PreferVerticalHinting
}
