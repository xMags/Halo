import QtQuick
import Halo.App

// The indeterminate bar: a 3 px line with an accent segment sliding across.
Item {
    id: root

    implicitWidth: 200
    implicitHeight: 3
    clip: true

    Rectangle {
        id: segment

        width: root.width * 0.4
        height: root.height
        radius: 1.5
        color: HaloTheme.palette.accent

        NumberAnimation on x {
            from: -segment.width
            to: segment.width * 2.5
            duration: 1600
            easing.type: Easing.InOutQuad
            loops: Animation.Infinite
            running: root.visible
        }
    }
}
