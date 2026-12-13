import QtQuick

// The title page's own palette, the Tauri page's `.detail-screen` variables
// (detail.css) in each theme: inks, glass and fades tuned for sitting on the
// title's art. Light frosts the art white under a pale ground with dark ink
// and a dark main button. Badges and play circles sit on posters and stills,
// so they stay dark in both.
QtObject {
    property bool light: false

    readonly property color ground: light ? "#f4f6fa" : "#0b0b0d"
    readonly property color ink: light ? "#0e1220" : "#f5f5f7"
    readonly property color inkInverse: light ? "#ffffff" : "#0b0b0d"

    function inkAt(alpha) {
        return light ? Qt.rgba(14 / 255, 18 / 255, 32 / 255, alpha)
                     : Qt.rgba(245 / 255, 245 / 255, 247 / 255, alpha)
    }
    function groundAt(alpha) {
        return light ? Qt.rgba(244 / 255, 246 / 255, 250 / 255, alpha)
                     : Qt.rgba(11 / 255, 11 / 255, 13 / 255, alpha)
    }

    readonly property color ink86: inkAt(0.86)
    readonly property color ink78: inkAt(0.78)
    readonly property color ink74: inkAt(0.74)
    readonly property color ink72: inkAt(0.72)
    readonly property color ink55: inkAt(0.55)
    readonly property color ink50: inkAt(0.5)
    readonly property color ink45: inkAt(0.45)
    readonly property color ink40: inkAt(0.4)

    readonly property color glassFill: light ? Qt.rgba(1, 1, 1, 0.6) : Qt.rgba(22 / 255, 22 / 255, 26 / 255, 0.48)
    readonly property color glassEdge: light ? Qt.rgba(14 / 255, 18 / 255, 32 / 255, 0.09) : Qt.rgba(1, 1, 1, 0.1)
    readonly property color glassLine: light ? Qt.rgba(14 / 255, 18 / 255, 32 / 255, 0.08) : Qt.rgba(1, 1, 1, 0.09)
    readonly property color glassShine: light ? Qt.rgba(1, 1, 1, 0.6) : Qt.rgba(1, 1, 1, 0.06)
    readonly property color glassShadow: light ? Qt.rgba(16 / 255, 24 / 255, 40 / 255, 0.08) : Qt.rgba(0, 0, 0, 0.25)
    readonly property color focus: light ? "#9a7400" : "#f8e7a6"
    readonly property color goldLo: light ? "#a87812" : "#c79a2e"
    readonly property color goldHi: light ? "#d9a520" : "#f8e7a6"
    readonly property color backdropDim: light ? Qt.rgba(244 / 255, 246 / 255, 250 / 255, 0.82) : Qt.rgba(8 / 255, 8 / 255, 10 / 255, 0.62)
    readonly property real scrim0: light ? 0.94 : 0.86
    readonly property real scrim34: light ? 0.76 : 0.52
    readonly property real scrim62: light ? 0.18 : 0.1
    readonly property real scrim100: light ? 0.28 : 0.32
    readonly property color skeleton: light ? Qt.rgba(14 / 255, 18 / 255, 32 / 255, 0.07) : Qt.rgba(1, 1, 1, 0.08)
    readonly property color art: light ? Qt.rgba(14 / 255, 18 / 255, 32 / 255, 0.04) : Qt.rgba(1, 1, 1, 0.05)
    readonly property color artRing: light ? Qt.rgba(14 / 255, 18 / 255, 32 / 255, 0.06) : Qt.rgba(1, 1, 1, 0.06)
    readonly property color hover: light ? Qt.rgba(14 / 255, 18 / 255, 32 / 255, 0.04) : Qt.rgba(1, 1, 1, 0.06)
    readonly property color current: light ? Qt.rgba(14 / 255, 18 / 255, 32 / 255, 0.03) : Qt.rgba(1, 1, 1, 0.05)
    readonly property color meterTrack: light ? Qt.rgba(14 / 255, 18 / 255, 32 / 255, 0.09) : Qt.rgba(1, 1, 1, 0.1)
    readonly property color meter: inkAt(0.7)
    readonly property color barTrack: light ? Qt.rgba(14 / 255, 18 / 255, 32 / 255, 0.14) : Qt.rgba(1, 1, 1, 0.2)
    readonly property color barFrom: inkAt(0.7)
    readonly property color barTo: light ? "#0e1220" : "#ffffff"
    readonly property color certStroke: light ? Qt.rgba(14 / 255, 18 / 255, 32 / 255, 0.35) : Qt.rgba(1, 1, 1, 0.35)
    readonly property color round: light ? Qt.rgba(1, 1, 1, 0.7) : Qt.rgba(1, 1, 1, 0.12)
    readonly property color roundHover: light ? Qt.rgba(1, 1, 1, 0.9) : Qt.rgba(1, 1, 1, 0.2)
    readonly property color roundOn: inkAt(0.92)
    readonly property color roundOnHover: light ? "#262b3a" : "#ffffff"
    readonly property color browse: light ? Qt.rgba(14 / 255, 18 / 255, 32 / 255, 0.06) : Qt.rgba(1, 1, 1, 0.1)
    readonly property color browseHover: light ? Qt.rgba(14 / 255, 18 / 255, 32 / 255, 0.1) : Qt.rgba(1, 1, 1, 0.18)
    readonly property color pager: light ? Qt.rgba(14 / 255, 18 / 255, 32 / 255, 0.05) : Qt.rgba(1, 1, 1, 0.08)
    readonly property color playHover: light ? "#262b3a" : "#ffffff"
    readonly property color playPressed: light ? "#3a4052" : "#e4e4e8"
    readonly property color linkLine: light ? Qt.rgba(14 / 255, 18 / 255, 32 / 255, 0.25) : Qt.rgba(1, 1, 1, 0.25)
    readonly property color compactFill: light ? Qt.rgba(244 / 255, 246 / 255, 250 / 255, 0.72) : Qt.rgba(16 / 255, 16 / 255, 20 / 255, 0.6)
    readonly property color tipFill: light ? Qt.rgba(1, 1, 1, 0.92) : Qt.rgba(28 / 255, 28 / 255, 32 / 255, 0.82)
    readonly property color liftShadow: light ? Qt.rgba(16 / 255, 24 / 255, 40 / 255, 0.18) : Qt.rgba(0, 0, 0, 0.5)
    /// Lifts the logo and name off dark art; on the pale page it would smudge them.
    readonly property bool shadowTitle: !light
    // Badges and play circles on posters and stills: dark in both themes.
    readonly property color badge: Qt.rgba(10 / 255, 10 / 255, 12 / 255, 0.7)
    readonly property color playCircle: Qt.rgba(0, 0, 0, 0.55)
    readonly property color badgeInk: "#f5f5f7"
}
