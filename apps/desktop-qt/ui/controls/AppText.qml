import QtQuick

// The app's text item. Text is drawn by Windows' own rasteriser (ClearType,
// hinted to the pixel grid; main.cpp makes it the default), the sharpest at
// a fractional scale such as 125%, where Qt's distance fields and outlines
// both read soft. ClearType smooths across but not down, so the curves of
// headings show steps; text from 20 px up is drawn from its outlines,
// smooth both ways. Measured at 125% on Inter: body and card text (12 to
// 18 px) is visibly crisper in ClearType than in outlines.
Text {
    id: root

    /// The size asked for, in pixels: a size in points is 4/3 px (Qt counts
    /// 96 logical dots per inch).
    readonly property real requestedPixelSize: font.pixelSize > 0 ? font.pixelSize : font.pointSize * 4 / 3
    readonly property bool drawsOutlines: requestedPixelSize >= 20

    renderType: drawsOutlines ? Text.CurveRendering : Text.NativeRendering
    font.hintingPreference: Font.PreferVerticalHinting
}
