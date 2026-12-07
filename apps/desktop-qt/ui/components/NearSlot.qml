import QtQuick
import Halo.App

// A card's place in a long grid that is built only while the card is near
// the screen, as Home's shelves are: within a screen of the view above or
// below. A slot far away, or on a page that is hidden, holds no card, so a
// page listing hundreds of titles keeps only the cards around the view (each
// holds its decoded poster and its layers). The card is built over the frames
// that follow, not in the one that brought it near, and until it is in, the
// slot shows a still placeholder in the art's shape.
//
// The slot is the cell: give it the card's width and height, so the grid
// lays out the same whether the card is built or not. The card goes in
// `sourceComponent` and sizes itself to the slot.
//
// The page says what counts as near (`nearWindow`): a stretch of its content
// that moves in steps of its scroll, so hundreds of slots are not looked at
// again on every frame of a scroll. A slot never reads the scroll itself,
// since a binding reads again whatever it reads. A page works it out as
//
//     readonly property rect nearWindow: {
//         const step = 240
//         const from = Math.floor(view.contentY / step) * step
//         return Qt.rect(view.contentHeight, from - view.height - step, 0,
//                        view.height * 3 + step * 2)
//     }
//
// `y` and `height` are the stretch, a screen either side of the view and a
// step more; `x` is the content's height, there only so the window changes
// (and slots look again) when what lies above a grid changes size.
Loader {
    id: root

    /// The view the slot scrolls in: its content is what `nearWindow`
    /// measures.
    required property Flickable flickable
    /// The near stretch of the view's content: from `y`, `height` long.
    required property rect nearWindow
    /// Whether the slot may hold a card at all: its page is showing.
    property bool live: true
    /// The placeholder's art: its height and corner radius.
    property real placeholderHeight: width * 1.5
    property real placeholderRadius: 10

    /// Within a screen of the view, above or below.
    readonly property bool near: root.nearOf(root.nearWindow, root.x, root.y)

    /// Whether the slot lies in `window`. `x` and `y` are what the slot's
    /// place depends on, passed in so the binding reads it again when the
    /// grid moves it; the place itself is mapped.
    function nearOf(window: rect, x: real, y: real): bool {
        if (!root.flickable || !root.parent)
            return false
        const top = root.mapToItem(root.flickable.contentItem, 0, 0).y
        return top + root.height >= window.y && top <= window.y + window.height
    }

    active: root.live && root.near
    asynchronous: true

    Rectangle {
        width: parent.width
        height: root.placeholderHeight
        visible: root.status !== Loader.Ready
        radius: root.placeholderRadius
        color: HaloTheme.palette.subtleHover
        opacity: 0.45
    }
}
