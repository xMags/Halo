import QtQuick
import Halo.App

// A placeholder block that pulses while the real content loads.
Rectangle {
    id: root

    radius: 4
    color: HaloTheme.palette.subtleHover
    opacity: 0.45

    SequentialAnimation on opacity {
        loops: Animation.Infinite
        running: root.visible

        NumberAnimation {
            from: 0.45
            to: 0.95
            duration: 1400
            easing.type: Easing.InOutQuad
        }
        NumberAnimation {
            from: 0.95
            to: 0.45
            duration: 1400
            easing.type: Easing.InOutQuad
        }
    }
}
