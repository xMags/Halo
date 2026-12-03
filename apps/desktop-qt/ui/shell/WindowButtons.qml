pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import Halo.App

// The three window buttons, drawn by the app where the platform leaves the
// title bar to it: 46 px wide, as tall as the bar, close turning red under
// the pointer. A press never leaves one focused, so the page's own keys
// (the player's Space and F) keep working after a click here.
Row {
    id: root

    required property WindowPair windowFrame
    property color ink: HaloTheme.palette.textSecondary
    property color inkHovered: HaloTheme.palette.textPrimary

    component CaptionButton: Rectangle {
        id: button

        /// "minimize", "maximize", "restore" or "close".
        required property string glyph
        property bool closes: false
        readonly property color stroke: {
            if (!hover.hovered)
                return root.ink
            return closes ? "#ffffff" : root.inkHovered
        }

        signal clicked()

        width: 46
        height: root.height
        color: {
            if (!hover.hovered)
                return "transparent"
            return closes ? HaloTheme.palette.dangerFill : HaloTheme.palette.subtleHover
        }

        Accessible.role: Accessible.Button

        // Drawn on a 12-unit square shown at 11 px, as the design's are.
        Shape {
            anchors.centerIn: parent
            width: 12
            height: 12
            scale: 11 / 12
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                strokeColor: button.stroke
                strokeWidth: 1.2
                fillColor: "transparent"
                capStyle: ShapePath.FlatCap
                joinStyle: ShapePath.MiterJoin

                PathSvg {
                    path: {
                        switch (button.glyph) {
                        case "minimize":
                            return "M1 6 L11 6"
                        case "maximize":
                            return "M1.5 1.5 H10.5 V10.5 H1.5 Z"
                        case "restore":
                            return "M1.5 3.5 H8.5 V10.5 H1.5 Z M3.5 1.5 H10.5 V8.5"
                        default:
                            return "M2 2 L10 10 M10 2 L2 10"
                        }
                    }
                }
            }
        }

        HoverHandler {
            id: hover
        }

        TapHandler {
            onTapped: button.clicked()
        }
    }

    CaptionButton {
        glyph: "minimize"
        Accessible.name: qsTr("Minimise")
        onClicked: root.windowFrame.minimize()
    }

    CaptionButton {
        glyph: root.windowFrame.maximized ? "restore" : "maximize"
        Accessible.name: root.windowFrame.maximized ? qsTr("Restore") : qsTr("Maximise")
        onClicked: root.windowFrame.toggleMaximized()
    }

    CaptionButton {
        glyph: "close"
        closes: true
        Accessible.name: qsTr("Close")
        onClicked: root.windowFrame.requestClose()
    }
}
