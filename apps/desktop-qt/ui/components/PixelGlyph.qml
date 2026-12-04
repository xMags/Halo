import QtQuick
import Halo.App

// One icon-font glyph, centred in its parent with its baseline and origin on
// whole device pixels of the window, and fully hinted, as Windows draws its
// own caption glyphs. At a fractional scale (125%) plain centring leaves the
// baseline between pixels, so a one-pixel stroke lights two rows (the
// maximize square's top edge read as a smudge), and vertical-only hinting
// let the sides spread over two columns. PixelAlign keeps the place as the
// page scrolls and the window resizes.
Text {
    anchors.centerIn: parent
    renderType: Text.NativeRendering
    font.hintingPreference: Font.PreferFullHinting
    textFormat: Text.PlainText
    PixelAlign.enabled: true
    PixelAlign.baseline: true
}
