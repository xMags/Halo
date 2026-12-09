import QtQuick

// The app's text item. Text is drawn from its outlines in grayscale, the way
// WinUI draws text: no ClearType colour fringes, which read as grain on dark
// and coloured fills, and curves smooth in both directions. main.cpp makes
// the same the default for every other text item.
Text {
    renderType: Text.CurveRendering
    font.hintingPreference: Font.PreferVerticalHinting
}
