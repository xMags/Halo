pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import Halo.App

// The three window buttons, drawn by the app where the platform leaves the
// title bar to it, the way Windows draws its own: 46 px wide, as tall as the
// bar, the system's caption glyphs at 10 px, dimmed while the window is
// inactive, close turning red under the pointer. A press never leaves one
// focused, so the page's own keys (the player's Space and F) keep working
// after a click here.
Row {
    id: root

    required property AppWindow windowFrame
    property color ink: HaloTheme.palette.textPrimary
    property color inkInactive: HaloTheme.palette.textTertiary

    /// The font Windows draws its caption buttons with: Segoe Fluent Icons
    /// on Windows 11, Segoe MDL2 Assets on Windows 10 (same code points).
    /// Empty elsewhere, which draws the glyphs as lines instead.
    readonly property string glyphFamily: {
        const families = Qt.fontFamilies()
        if (families.indexOf("Segoe Fluent Icons") >= 0)
            return "Segoe Fluent Icons"
        if (families.indexOf("Segoe MDL2 Assets") >= 0)
            return "Segoe MDL2 Assets"
        return ""
    }

    component CaptionButton: Rectangle {
        id: button

        /// "minimize", "maximize", "restore" or "close".
        required property string glyph
        property bool closes: false
        readonly property bool hot: hover.hovered || tap.pressed
        readonly property color stroke: {
            if (closes && hot)
                return "#ffffff"
            return Window.active ? root.ink : root.inkInactive
        }

        signal clicked()

        width: 46
        height: root.height
        color: {
            if (!hot)
                return "transparent"
            if (closes)
                return tap.pressed ? Qt.alpha(HaloTheme.palette.dangerFill, 0.9) : HaloTheme.palette.dangerFill
            return tap.pressed ? HaloTheme.palette.subtlePressed : HaloTheme.palette.subtleHover
        }

        Accessible.role: Accessible.Button

        // On whole device pixels, as the system's own buttons are; between
        // pixels the one-pixel lines blur.
        PixelGlyph {
            visible: root.glyphFamily.length > 0
            // ChromeMinimize, ChromeMaximize, ChromeRestore, ChromeClose.
            text: {
                switch (button.glyph) {
                case "minimize":
                    return String.fromCharCode(0xE921)
                case "maximize":
                    return String.fromCharCode(0xE922)
                case "restore":
                    return String.fromCharCode(0xE923)
                default:
                    return String.fromCharCode(0xE8BB)
                }
            }
            color: button.stroke
            font.family: root.glyphFamily
            font.pixelSize: 10
        }

        // Without the system font: the same glyphs as lines, on a 10 px square.
        Shape {
            anchors.centerIn: parent
            width: 10
            height: 10
            visible: root.glyphFamily.length === 0
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                strokeColor: button.stroke
                strokeWidth: 1
                fillColor: "transparent"
                capStyle: ShapePath.FlatCap
                joinStyle: ShapePath.MiterJoin

                PathSvg {
                    path: {
                        switch (button.glyph) {
                        case "minimize":
                            return "M0 5 L10 5"
                        case "maximize":
                            return "M0.5 0.5 H9.5 V9.5 H0.5 Z"
                        case "restore":
                            return "M0.5 2.5 H7.5 V9.5 H0.5 Z M2.5 0.5 H9.5 V7.5"
                        default:
                            return "M0.5 0.5 L9.5 9.5 M9.5 0.5 L0.5 9.5"
                        }
                    }
                }
            }
        }

        HoverHandler {
            id: hover
        }

        TapHandler {
            id: tap

            onTapped: button.clicked()
        }
    }

    // The buttons the desktop asks for, in its order.
    Repeater {
        model: root.windowFrame.captionButtons

        delegate: CaptionButton {
            required property string modelData

            glyph: modelData === "maximize" && root.windowFrame.maximized ? "restore" : modelData
            closes: modelData === "close"
            Accessible.name: {
                switch (modelData) {
                case "minimize":
                    return qsTr("Minimise")
                case "maximize":
                    return root.windowFrame.maximized ? qsTr("Restore") : qsTr("Maximise")
                default:
                    return qsTr("Close")
                }
            }
            onClicked: {
                switch (modelData) {
                case "minimize":
                    root.windowFrame.minimize()
                    break
                case "maximize":
                    root.windowFrame.toggleMaximized()
                    break
                default:
                    root.windowFrame.requestClose()
                }
            }
        }
    }
}
