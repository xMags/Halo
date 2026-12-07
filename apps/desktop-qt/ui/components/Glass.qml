import QtQuick
import QtQuick.Window
import Halo.App
import QtQuick.Effects

// Frosted glass: what lies behind, blurred and saturated, under a translucent
// fill with a faint edge, an inset shine along the top and a soft shadow.
// The values default to the Tauri title page's `.glass` (detail.css):
// blur(28px) saturate(1.4), radius 18, 0 20px 50px shadow.
//
// QML cannot read the pixels under an item, so the glass is told which item
// is behind it (`backdrop`, never an ancestor of the glass) and copies the
// matching part of it. The blur stays inside the glass's own rounded shape.
// The copied part follows the glass wherever it moves; a transform moving it
// (an animated `Translate`) also goes in `tracking`.
//
// Over a backdrop that holds still while the glass moves (a pinned page
// picture under scrolling panels), the glass can draw from a FrostLayer
// made once for all of them (`frost`) instead of blurring its own copy on
// every frame it moves.
//
// A `tinted` glass also takes the colour of what is behind it: its fill moves
// toward the hue of the frosted part's average (worked out on the graphics
// card, from the copy's smallest mip level), so it warms over a sunset and
// cools over the sea, and follows a moving picture as it changes.
Item {
    id: root

    /// The item whose pixels the glass frosts.
    property Item backdrop: null
    /// A FrostLayer of `backdrop`, made with this glass's `blurRadius` and
    /// `saturate`: the glass draws its part of that, blurred once, rather
    /// than copying and blurring its own (where shaders are built: Windows).
    /// Not for a `tinted` glass, nor one on a `ground`, which keep their own.
    property FrostLayer frost: null
    /// Any value that changes when a transform moves the glass over the
    /// backdrop. Positions, scrolls and layouts are followed without it.
    property var tracking: null
    property real radius: 18
    property color fill: Qt.rgba(22 / 255, 22 / 255, 26 / 255, 0.48)
    property color edge: Qt.rgba(1, 1, 1, 0.1)
    property color shine: Qt.rgba(1, 1, 1, 0.06)
    property color shadowColor: Qt.rgba(0, 0, 0, 0.25)
    /// The CSS blur radius, in pixels.
    property real blurRadius: 28
    /// The CSS saturate() factor.
    property real saturate: 1.4
    property bool shadow: true
    /// Drawn under the frost, for a backdrop with see-through parts (a grid's
    /// gaps): without it, what lies there shows through the glass unfrosted.
    property color ground: "transparent"
    /// Takes the colour of what is behind it.
    property bool tinted: false
    /// How far the fill moves toward that colour, 0 to 1.
    property real tintStrength: 0.45
    /// How bright the tint is, as its strongest channel: low for dark glass,
    /// high for light.
    property real tintBrightness: 0.32
    /// Whether there is something to frost: a backdrop, and a size to copy.
    readonly property bool frosted: backdrop !== null && width > 0 && height > 0
                                    && area.width > 0 && area.height > 0
    /// Drawn from the shared `frost`, not from a copy of its own.
    readonly property bool sharedFrost: root.frost !== null && root.frost.backdrop === root.backdrop
                                        && root.frost.ready && !root.tinted && root.ground.a === 0
                                        && Qt.platform.os === "windows"
    /// Drawing from a copy of its own.
    readonly property bool ownFrost: root.frosted && !root.sharedFrost

    // The copy reaches past the glass by the blur's reach, so its edges blur
    // into real pixels rather than into nothing.
    readonly property real reach: Math.ceil(root.blurRadius * 1.5)
    // How much smaller the frosted copy is made before blurring.
    readonly property real downscale: Math.max(1, root.blurRadius / 7)
    // Where the glass sits on the backdrop, and the part of the backdrop
    // copied: reaching past the glass by `reach`, but never past the
    // backdrop's own edges.
    // Where the glass and the backdrop sit, summed up their chains of
    // parents: whatever moves an item above either (a layout, a scroll, a
    // resize) changes this.
    readonly property point chainOffset: {
        let x = 0
        let y = 0
        for (let item = root; item; item = item.parent) {
            x += item.x
            y += item.y
        }
        for (let item = root.backdrop; item; item = item.parent) {
            x -= item.x
            y -= item.y
        }
        return Qt.point(x, y)
    }
    readonly property point origin: root.placeOver(root.backdrop, root.chainOffset, root.tracking)

    /// The glass's place on `backdrop`. `chain` and `tracking` are what the
    /// place depends on, passed in so the binding re-reads it when either
    /// changes; the place itself is mapped, which also counts transforms
    /// (an animated `Translate`, reported through `tracking`).
    function placeOver(backdrop: Item, chain: point, tracking: var): point {
        return backdrop ? root.mapToItem(backdrop, 0, 0) : Qt.point(0, 0)
    }
    readonly property rect area: {
        if (!root.backdrop)
            return Qt.rect(0, 0, 0, 0)
        let left = root.origin.x - root.reach
        let top = root.origin.y - root.reach
        let right = root.origin.x + root.width + root.reach
        let bottom = root.origin.y + root.height + root.reach
        // Past the backdrop's edges there is nothing to copy. On a ground,
        // that nothing is copied too, as clear, so the frost still spans the
        // whole glass; without one, the copy stops at the edges, where a
        // clear part would let what is under the glass show through.
        if (root.ground.a === 0) {
            left = Math.max(0, left)
            top = Math.max(0, top)
            right = Math.min(root.backdrop.width, right)
            bottom = Math.min(root.backdrop.height, bottom)
        }
        return Qt.rect(left, top, Math.max(0, right - left), Math.max(0, bottom - top))
    }

    RectangularShadow {
        anchors.fill: parent
        visible: root.shadow
        offset.y: 20
        blur: 50
        radius: root.radius
        color: root.shadowColor
    }

    ShaderEffectSource {
        id: copy

        width: root.area.width
        height: root.area.height
        visible: false
        sourceItem: root.ownFrost ? root.backdrop : null
        sourceRect: root.area
        // Copied at a quarter of the size and blurred there: the effect's
        // widest blur at full size falls short of a CSS backdrop blur.
        textureSize: Qt.size(Math.max(1, Math.round(width / root.downscale)),
                             Math.max(1, Math.round(height / root.downscale)))
        smooth: true
        // Its levels down to 1 x 1 are the average the tint is read from.
        mipmap: root.tinted
        live: true
        recursive: false
    }

    Item {
        id: shape

        x: root.area.x - root.origin.x
        y: root.area.y - root.origin.y
        width: root.area.width
        height: root.area.height
        visible: false
        layer.enabled: root.ownFrost

        Rectangle {
            x: -shape.x
            y: -shape.y
            width: root.width
            height: root.height
            radius: root.radius
            color: "black"
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: root.ground.a > 0
        radius: root.radius
        color: root.ground
    }

    MultiEffect {
        x: shape.x
        y: shape.y
        width: shape.width
        height: shape.height
        visible: root.ownFrost
        source: copy
        // The copy already reaches past the glass; padding would draw the
        // blur outside the shape the mask cuts.
        autoPaddingEnabled: false
        blurEnabled: true
        blurMax: 64
        blur: 1
        saturation: root.saturate - 1
        maskEnabled: true
        maskSource: shape
        // The shape's alpha, antialiased corners included, is the opacity.
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1
    }

    // The shared frost's part under the glass, cut by its rounded frame, in
    // one pass: moving the glass only moves where it reads.
    ShaderEffect {
        anchors.fill: parent
        visible: root.sharedFrost && root.frosted

        property variant source: root.frost ? root.frost.texture : null
        property size frame: Qt.size(width, height)
        property real radius: root.radius
        property real pixelRatio: Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1
        // The glass's frame on the backdrop, as fractions of the backdrop.
        property point origin: root.backdrop
                               ? Qt.point(root.origin.x / root.backdrop.width, root.origin.y / root.backdrop.height)
                               : Qt.point(0, 0)
        property size extent: root.backdrop
                              ? Qt.size(width / root.backdrop.width, height / root.backdrop.height)
                              : Qt.size(1, 1)

        fragmentShader: "qrc:/qt/qml/Halo/Ui/shaders/glass_frost.frag.qsb"
    }

    // The fill, tinted by the backdrop's colour where the shader is built
    // (Windows); else plain.
    readonly property bool exactTint: root.tinted && root.frosted && Qt.platform.os === "windows"

    ShaderEffect {
        anchors.fill: parent
        visible: root.exactTint

        property size frame: Qt.size(width, height)
        property real radius: root.radius
        property real pixelRatio: Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1
        property color base: root.fill
        property real strength: root.tintStrength
        property real brightness: root.tintBrightness
        property var source: copy

        fragmentShader: "qrc:/qt/qml/Halo/Ui/shaders/glass_tint.frag.qsb"
    }

    Rectangle {
        anchors.fill: parent
        radius: root.radius
        color: root.exactTint ? "transparent" : root.fill
        border.width: PixelAlign.pixels(1)
        PixelAlign.enabled: true
        border.color: root.edge
    }

    // The inset shine: one light pixel along the inside of the top edge.
    Rectangle {
        x: root.radius
        y: 1
        width: Math.max(0, root.width - 2 * root.radius)
        height: PixelAlign.hairline
        PixelAlign.enabled: true
        color: root.shine
    }
}
