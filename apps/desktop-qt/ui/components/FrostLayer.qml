import QtQuick
import QtQuick.Effects

// A still backdrop frosted once, for every Glass over it to draw its own part
// of (Glass's `frost`). A Glass frosting on its own copies and blurs its part
// of the backdrop again on every frame it moves, so a page of panels
// scrolling over a pinned picture re-blurs that picture for each panel, each
// frame. Here the blur is made once and kept: it is made again only when the
// backdrop itself changes (its picture arrives or settles, the window is
// resized), and a moving glass only reads a different part of it.
//
// It blurs as a Glass with the same `blurRadius` and `saturate` does, so a
// panel looks the same either way. Only for a backdrop that holds still while
// the glass moves over it: one with moving content (a video, a scrolled list)
// needs each glass's own copy.
Item {
    id: root

    /// The item frosted. Never an ancestor of a Glass drawing from it.
    property Item backdrop: null
    /// The CSS blur radius, in pixels, as Glass's.
    property real blurRadius: 28
    /// The CSS saturate() factor, as Glass's.
    property real saturate: 1.4

    /// The frosted backdrop, as a texture for a Glass's shader, covering the
    /// backdrop's whole area.
    readonly property Item texture: blurred
    /// Whether there is something frosted to draw.
    readonly property bool ready: backdrop !== null && backdrop.width > 0 && backdrop.height > 0

    // As Glass: copied at a fraction of the size and blurred there, since the
    // effect's widest blur at full size falls short of a CSS backdrop blur.
    readonly property real downscale: Math.max(1, root.blurRadius / 7)
    readonly property size frostSize: Qt.size(
        Math.max(1, Math.round((root.backdrop ? root.backdrop.width : 1) / root.downscale)),
        Math.max(1, Math.round((root.backdrop ? root.backdrop.height : 1) / root.downscale)))

    visible: false

    ShaderEffectSource {
        id: copy

        width: root.backdrop ? root.backdrop.width : 0
        height: root.backdrop ? root.backdrop.height : 0
        visible: false
        sourceItem: root.ready ? root.backdrop : null
        textureSize: root.frostSize
        smooth: true
        // Redrawn only when the backdrop changes: a still one costs nothing.
        live: true
        recursive: false
    }

    // The blur at the backdrop's size, as Glass's effect has it, kept as a
    // texture at the copy's size: the blurred picture holds no detail a
    // larger one would keep.
    MultiEffect {
        id: blurred

        width: copy.width
        height: copy.height
        source: copy
        autoPaddingEnabled: false
        blurEnabled: true
        blurMax: 64
        blur: 1
        saturation: root.saturate - 1
        layer.enabled: root.ready
        layer.textureSize: root.frostSize
        layer.smooth: true
    }
}
