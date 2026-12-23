import QtQuick
import Halo.App
import Halo.Ui

// The counter of plays as one line, filled by the share of the plan's plays
// that is left: amber when few are. One look for every plan, however many
// plays it has.
Rectangle {
    id: root

    /// `AllowanceModel.meter`.
    required property var meter
    property color litColor: HaloTheme.palette.accent
    property color lowColor: HaloTheme.palette.caution
    property color spentColor: Qt.alpha(HaloTheme.palette.textQuaternary, 0.35)

    readonly property int limit: meter.limit || 0
    readonly property real shareLeft: limit > 0 ? (meter.remaining || 0) / limit : 0

    implicitWidth: 120
    implicitHeight: 4
    radius: height / 2
    color: spentColor
    visible: limit > 0

    Rectangle {
        visible: root.shareLeft > 0
        // Never shorter than a dot: one play of many still shows.
        width: Math.max(height, root.width * root.shareLeft)
        height: root.height
        radius: root.radius
        color: root.meter.tone === "low" ? root.lowColor : root.litColor
    }
}
