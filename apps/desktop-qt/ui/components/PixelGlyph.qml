import QtQuick

// One icon-font glyph, centred in its parent on whole device pixels of the
// window. At a fractional scale (125%) plain centring puts a glyph between
// pixels, where ClearType spreads its one-pixel strokes over two (soft), or
// hinting drops one (a clock losing a hand). Its place follows the parent's
// size and the window's, which covers the rail and the title bar; a glyph
// inside scrolled content keeps its last place.
Text {
    id: glyph

    function place() {
        const box = glyph.parent
        if (box === null)
            return
        const ratio = Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1
        const at = box.mapToItem(null, 0, 0)
        glyph.x = Math.round((at.x + (box.width - glyph.implicitWidth) / 2) * ratio) / ratio - at.x
        glyph.y = Math.round((at.y + (box.height - glyph.implicitHeight) / 2) * ratio) / ratio - at.y
    }

    renderType: Text.NativeRendering
    font.hintingPreference: Font.PreferVerticalHinting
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
