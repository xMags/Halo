import QtQuick

// The Downloads page's own palette (`.dl-screen` in downloads.css): the
// phone app's colours rather than the shell's, in each theme. Light keeps
// the structure with the app's light inks; its solid button is the accent.
QtObject {
    property bool light: false

    readonly property color bg: light ? "#f4f6fa" : "#0a0c11"
    readonly property color surface: light ? "#ffffff" : "#14161d"
    readonly property color surfaceHigh: light ? "#eef0f4" : "#1c202a"
    readonly property color surfaceHover: light ? "#e5e8ee" : "#232836"
    readonly property color border: light ? "#dde1e8" : "#252a35"
    readonly property color text: light ? "#0e1220" : "#f4f6fb"
    readonly property color meta: light ? "#3b4354" : "#c7cdd9"
    readonly property color dim: light ? "#5d6577" : "#8b93a5"
    readonly property color faint: light ? "#8a92a3" : "#6f7789"
    readonly property color accent: light ? "#0070e0" : "#0a84ff"
    readonly property color accentLight: light ? "#3d93ee" : "#4cc2ff"
    /// The page's accent ink (`--ac` inside the page).
    readonly property color ink: light ? "#0070e0" : "#4cc2ff"
    readonly property color accentTint: light ? Qt.rgba(0, 112 / 255, 224 / 255, 0.1) : Qt.rgba(10 / 255, 132 / 255, 1, 0.16)
    readonly property color danger: light ? "#d1343b" : "#ff6b6b"
    readonly property color gold: light ? "#f2bd4f" : "#ffd479"
    readonly property color goldInk: "#14161d"
    readonly property color caution: light ? "#a45f00" : "#ffd479"
    readonly property color track: light ? Qt.rgba(20 / 255, 22 / 255, 29 / 255, 0.08) : Qt.rgba(244 / 255, 246 / 255, 251 / 255, 0.08)
    readonly property color cardHoverStroke: light ? Qt.rgba(14 / 255, 18 / 255, 32 / 255, 0.35) : Qt.rgba(244 / 255, 246 / 255, 251 / 255, 0.45)
}
