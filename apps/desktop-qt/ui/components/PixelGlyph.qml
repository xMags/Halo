import QtQuick

// One icon-font glyph, centred in its parent with its baseline and origin on
// whole device pixels of the window, and fully hinted, as Windows draws its
// own caption glyphs. At a fractional scale (125%) plain centring leaves the
// baseline between pixels, so a one-pixel stroke lights two rows (the
// maximize square's top edge read as a smudge), and vertical-only hinting
// let the sides spread over two columns. Its place follows the parent's size
// and the window's, which covers the rail and the title bar; a glyph inside
// scrolled content keeps its last place.
Text {
    id: glyph

    function place() {
        const box = glyph.parent
        if (box === null)
            return
        const ratio = Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1
        const at = box.mapToItem(null, 0, 0)
        glyph.x = Math.round((at.x + (box.width - glyph.implicitWidth) / 2) * ratio) / ratio - at.x
        // The baseline, not the box: the strokes hang from it.
        const ascent = glyph.baselineOffset
        const baseline = at.y + (box.height - glyph.implicitHeight) / 2 + ascent
        glyph.y = Math.round(baseline * ratio) / ratio - ascent - at.y
    }

    renderType: Text.NativeRendering
    font.hintingPreference: Font.PreferFullHinting
    textFormat: Text.PlainText

    onImplicitWidthChanged: place()
    onImplicitHeightChanged: place()
    onVisibleChanged: if (visible) place()
    Component.onCompleted: Qt.callLater(glyph.place)

    Connections {
        target: glyph.parent

        function onWidthChanged() { glyph.place() }
        function onHeightChanged() { glyph.place() }
        function onXChanged() { glyph.place() }
        function onYChanged() { glyph.place() }
    }

    Connections {
        target: glyph.Window.window

        function onWidthChanged() { Qt.callLater(glyph.place) }
        function onHeightChanged() { Qt.callLater(glyph.place) }
    }
}
