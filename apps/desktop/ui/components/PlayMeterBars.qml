pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// The counter of plays as thin bars: one per play, the ones left lit, amber
// when few are left. The number of bars is the server's; none are drawn for
// a count it does not draw.
Row {
    id: root

    /// `AllowanceModel.meter`.
    required property var meter
    property real barWidth: 22
    property real barHeight: 4
    property color litColor: HaloTheme.palette.accent
    property color lowColor: HaloTheme.palette.caution
    property color spentColor: HaloTheme.palette.textQuaternary

    spacing: 5
    visible: (meter.segments || 0) > 0

    Repeater {
        model: root.meter.segments || 0

        Rectangle {
            required property int index

            width: root.barWidth
            height: root.barHeight
            radius: height / 2
            color: index >= (root.meter.remaining || 0) ? root.spentColor
                 : root.meter.tone === "low" ? root.lowColor : root.litColor
        }
    }
}
