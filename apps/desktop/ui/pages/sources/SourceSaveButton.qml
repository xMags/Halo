import QtQuick
import QtQuick.Shapes
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A source's Save button: a filled download arrow while it can save, a busy
// ring while the video saves from this source, a check once it is saved.
// Only a ready one takes a click; Saving and Saved report rather than offer,
// so they stay at full strength. 44 px beside the pick's Play, 34 in a
// source's details.
T.AbstractButton {
    id: root

    /// `{state, label}` from `DownloadsModel.saveStateOf`.
    required property var saveState
    property bool prominent: false

    readonly property string phase: saveState.state || "ready"
    readonly property bool ready: phase === "ready"

    implicitHeight: prominent ? 44 : 34
    implicitWidth: content.implicitWidth + 32
    enabled: ready
    focusPolicy: Qt.TabFocus
    hoverEnabled: true
    text: saveState.label || ""
    Accessible.name: text

    background: Rectangle {
        radius: root.prominent ? 6 : 4
        color: root.ready && (root.hovered || root.down) ? HaloTheme.palette.controlHover : HaloTheme.palette.controlFill
        border.width: PixelAlign.grid.pixels(1)
        PixelAlign.enabled: true
        border.color: HaloTheme.palette.controlStroke

        FocusRing {
            controlRadius: parent.radius
            visible: root.visualFocus
        }
    }

    contentItem: Item {
        opacity: root.down ? 0.8 : 1

        Row {
            id: content

            anchors.centerIn: parent
            spacing: 8

            Item {
                anchors.verticalCenter: parent.verticalCenter
                width: 16
                height: 16

                // The filled arrow over its bar, drawn on a 24-unit square.
                Shape {
                    visible: root.ready
                    width: 24
                    height: 24
                    anchors.centerIn: parent
                    scale: 16 / 24
                    preferredRendererType: Shape.CurveRenderer

                    ShapePath {
                        strokeWidth: -1
                        // Read on the button: a path is no item, so it
                        // would see the app's theme, not this subtree's.
                        fillColor: root.HaloTheme.palette.textPrimary
                        PathSvg {
                            path: "M5 20h14v-2H5v2zM19 9h-4V3H9v6H5l7 7 7-7z"
                        }
                    }
                }

                ProgressRing {
                    visible: root.phase === "saving"
                    anchors.centerIn: parent
                    size: 14
                    color: HaloTheme.palette.textSecondary
                }

                Icon {
                    visible: root.phase === "saved"
                    anchors.centerIn: parent
                    name: "check"
                    size: 15
                    color: HaloTheme.palette.success
                }
            }

            AppText {
                anchors.verticalCenter: parent.verticalCenter
                text: root.text
                color: root.phase === "saved" ? HaloTheme.palette.success
                       : (root.phase === "saving" ? HaloTheme.palette.textSecondary : HaloTheme.palette.textPrimary)
                font.family: HaloTheme.sansFamily
                font.pixelSize: root.prominent ? 15 : 14
                font.weight: root.prominent ? Font.DemiBold : Font.Normal
                elide: Text.ElideRight
                textFormat: Text.PlainText
                // Centred in the button, the line can start half way down a
                // device pixel at 125%, which smears its horizontal strokes.
                PixelAlign.enabled: true
                PixelAlign.baseline: true
            }
        }
    }
}
