import QtQuick
import QtQuick.Window
import Halo.App

// One glyph of the app's icon set, drawn in a theme colour.
//   Icon { name: "home" }
//   Icon { set: "player"; name: "pause"; size: 20; color: "white" }
// The `fluent` set is drawn from the system's Segoe Fluent Icons font where
// Windows has it (the code points the Tauri app's FluentIcon.tsx uses), and
// from the bundled Fluent System Icons SVGs everywhere else. The `player`
// set is always the bundled stroked SVGs, as in the Tauri player.
Item {
    id: root

    /// The glyph: a name from the table below, or a file name under
    /// `icons/<set>/` without `.svg`.
    required property string name
    /// `fluent` for the shared glyphs, `player` for the player's own set.
    property string set: "fluent"
    property color color: HaloTheme.palette.textPrimary
    /// Side of the square glyph box.
    property real size: 16

    // Segoe Fluent Icons code points, name for name with FluentIcon.tsx.
    readonly property var codePoints: ({
        menu: 0xE700, home: 0xE80F, search: 0xE721, library: 0xE8F1, downloads: 0xE896,
        settings: 0xE713, play: 0xE768, close: 0xE711, chevronDown: 0xE70D,
        chevronDownSmall: 0xE96E, chevronUp: 0xE70E, copy: 0xE8C8, warning: 0xE7BA,
        radioBullet: 0xE915, back: 0xE72B, pause: 0xE769, retry: 0xE72C, folder: 0xE838,
        delete: 0xE74D, more: 0xE712, switchSource: 0xE8AB, clear: 0xE894,
        chevronLeft: 0xE76B, chevronRight: 0xE76C, star: 0xE734, starFilled: 0xE735,
        check: 0xE73E, clock: 0xE823, grip: 0xE76F, lock: 0xE72E, info: 0xE946,
        unfavorite: 0xE8D9, undo: 0xE7A7, checkList: 0xE762, openInNewWindow: 0xE8A7,
        video: 0xE714, globe: 0xE774, sort: 0xE8CB, playSolid: 0xF5B0, film: 0xE8B2,
        tv: 0xE7F4, person: 0xE77B, link: 0xE71B, idCard: 0xE779, filter: 0xE71C,
        plugin: 0xEA86, networkOff: 0xE7BA, add: 0xE710, theme: 0xE790, captions: 0xE7F0,
        signOut: 0xF3B1, sync: 0xE895, audio: 0xE767, autoplay: 0xE893, resume: 0xE81C,
        chat: 0xE8F2, decoding: 0xE9F5, font: 0xE8D2, cloudDownload: 0xEBD3, queue: 0xE8FD,
        changeFolder: 0xE8B7
    })
    readonly property int codePoint: root.set === "fluent" && HaloTheme.iconFamily.length > 0
                                     && root.codePoints[root.name] !== undefined
                                     && !root.onDesignGrid
                                     ? root.codePoints[root.name] : 0
    // The bundled SVGs are Fluent's 20 px design: drawn at exactly 20
    // device pixels every one-pixel stroke lands on a whole pixel. The
    // font's strokes are a fraction of a pixel wide at sizes such as 17.5
    // or 22.5 device pixels (14 and 18 px at 125%), so curves like the
    // clock's ring lit a second row in places. An icon that would be drawn
    // at 17 to 23 device pixels is drawn at 20 from its SVG instead, centred
    // in its own box (so layout does not move); others keep the font, as do
    // glyphs without an SVG.
    readonly property real deviceRatio: Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1
    readonly property bool onDesignGrid: root.set === "fluent"
                                         && Math.abs(root.size * root.deviceRatio - 20) <= 3
                                         && ["chevronDownSmall", "clear"].indexOf(root.name) < 0

    implicitWidth: root.size
    implicitHeight: root.size

    // Line glyphs: hinted ClearType on whole pixels keeps their one-pixel
    // strokes solid, where outlines would soften them.
    PixelGlyph {
        visible: root.codePoint !== 0
        text: root.codePoint !== 0 ? String.fromCodePoint(root.codePoint) : ""
        color: root.color
        font.family: HaloTheme.iconFamily
        font.pixelSize: root.size
    }

    Image {
        // Drawn at its design size, 20 device pixels, on the grid; or at the
        // box's own size in whole device pixels (the halo set's 2-unit
        // strokes need that: 19.2 px is exactly 24 device pixels at 125%).
        readonly property real side: root.onDesignGrid ? 20 / root.deviceRatio
                                                       : Math.round(root.size * root.deviceRatio) / root.deviceRatio

        anchors.centerIn: parent
        width: side
        height: side
        visible: root.codePoint === 0
        // On whole device pixels, so the design grid meets the screen's.
        PixelAlign.enabled: true
        // Rendered at the screen's real pixel size, so it is sharp at any scale.
        sourceSize: Qt.size(Math.round(side * root.deviceRatio), Math.round(side * root.deviceRatio))
        source: root.codePoint !== 0 ? ""
                : "image://halo-icons/" + root.set + "/" + root.name
                  + "?color=" + encodeURIComponent(root.color.toString())
    }
}
