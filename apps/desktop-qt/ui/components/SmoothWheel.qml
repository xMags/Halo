import QtQuick

// Browser-style mouse wheel scrolling for a vertical `flickable`, as the
// native app's pages scroll: each notch adds speed to one glide that dies
// away smoothly, so turning the wheel keeps the page moving at an even pace
// instead of restarting per notch. A notch travels Windows' "lines per
// notch" (three by default) times `lineDistance`: 120 px, about what a
// browser scrolls. Qt's own wheel handling moved about a third of that.
//
// Declare it beside the view, not inside it (a view's children become its
// content). Ctrl with the wheel and a sideways wheel are left to others;
// dragging, touch and keys stay the view's own. A view that is hidden stops
// its glide where it is.
Item {
    id: root

    required property Flickable flickable
    /// Pixels per wheel line.
    property real lineDistance: 40
    /// The share of the glide's speed lost per second.
    readonly property real decay: 0.999
    readonly property real decayRate: -Math.log(1 - decay)
    property real velocity: 0

    function stop() {
        velocity = 0
        glide.running = false
    }

    function step(seconds) {
        const view = root.flickable
        if (view === null || !view.visible || view.dragging) {
            stop()
            return
        }
        const top = view.originY - view.topMargin
        const bottom = Math.max(top, view.originY + view.contentHeight + view.bottomMargin - view.height)
        let y = view.contentY + velocity * seconds
        if (y <= top || y >= bottom) {
            y = Math.min(Math.max(y, top), bottom)
            velocity = 0
        }
        view.contentY = y
        velocity *= Math.exp(-decayRate * seconds)
        if (Math.abs(velocity) < 4)
            stop()
    }

    visible: false

    WheelHandler {
        parent: root.flickable
        target: null
        orientation: Qt.Vertical
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad

        onWheel: event => {
            const turn = event.angleDelta.y
            if (turn === 0 || (event.modifiers & Qt.ControlModifier) || root.flickable === null) {
                event.accepted = false
                return
            }
            const lines = Math.max(1, Application.styleHints.wheelScrollLines)
            // A turn down (negative delta) moves the page down.
            const distance = -turn / 120 * lines * root.lineDistance
            root.flickable.cancelFlick()
            root.velocity += distance * root.decayRate
            glide.running = true
            event.accepted = true
        }
    }

    FrameAnimation {
        id: glide

        // Capped, so a frame that came late does not jump the page.
        onTriggered: root.step(Math.min(frameTime, 0.05))
    }

    Connections {
        target: root.flickable

        function onVisibleChanged() {
            if (!root.flickable.visible)
                root.stop()
        }
    }
}
