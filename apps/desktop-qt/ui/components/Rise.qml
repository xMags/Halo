import QtQuick

// An entrance: the target fades in while rising into place, after a delay,
// on the curve the Tauri pages use (`cubic-bezier(.2, .8, .2, 1)`). Give the
// target a `Translate` and hand it over as `shift`; `restart()` replays it.
//   transform: Translate { id: lift }
//   Rise { id: rise; target: title; shift: lift; delay: 60 }
SequentialAnimation {
    id: root

    required property Item target
    required property Translate shift
    property int delay: 0
    property real distance: 14
    property int duration: 700

    PropertyAction {
        target: root.target
        property: "opacity"
        value: 0
    }
    PropertyAction {
        target: root.shift
        property: "y"
        value: root.distance
    }
    PauseAnimation {
        duration: root.delay
    }
    ParallelAnimation {
        NumberAnimation {
            target: root.target
            property: "opacity"
            to: 1
            duration: root.duration
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.2, 0.8, 0.2, 1, 1, 1]
        }
        NumberAnimation {
            target: root.shift
            property: "y"
            to: 0
            duration: root.duration
            easing.type: Easing.BezierSpline
            easing.bezierCurve: [0.2, 0.8, 0.2, 1, 1, 1]
        }
    }
}
