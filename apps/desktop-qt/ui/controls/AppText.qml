import QtQuick

// The app's text item. Small text is drawn by Windows' own rasteriser
// (ClearType, hinted to the pixel grid; main.cpp makes it the default), the
// most legible at small sizes and on a fractional scale such as 125%, where
// Qt's distance fields read soft. ClearType smooths across but not down, so
// the curves of larger and heavier text show steps; that text is drawn from
// its outlines instead, smooth both ways. Outlines are too soft for the
// smallest text, which keeps ClearType. The thresholds are the ones measured
// for the same displays in Last Music Player.
Text {
    id: root

    /// The size asked for, in pixels: a size in points is 4/3 px (Qt counts
    /// 96 logical dots per inch).
    readonly property real requestedPixelSize: font.pixelSize > 0 ? font.pixelSize : font.pointSize * 4 / 3
    readonly property bool drawsOutlines: requestedPixelSize >= 15
                                          || (requestedPixelSize >= 13 && font.weight >= Font.DemiBold)

    renderType: drawsOutlines ? Text.CurveRendering : Text.NativeRendering
    font.hintingPreference: Font.PreferVerticalHinting
}
