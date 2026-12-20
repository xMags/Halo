import QtQuick
import QtQuick.Shapes
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The best pick, in its own block: an info-stroked card with an accent wash
// toward its top left, Play and Save, and its details behind the chevron.
Item {
    id: root

    required property var pick
    required property var saveState
    property bool expanded: false
    property bool selected: false
    /// What was just copied from this card: "link", "file" or nothing.
    property string copied: ""

    signal play
    signal toggleDetails
    signal save
    signal copy(string what)

    implicitHeight: content.height

    Rectangle {
        anchors.fill: parent
        radius: 10
        color: HaloTheme.palette.cardFill
    }

    // The wash runs along the card's own diagonal-ish axis: from the top-left
    // corner toward (width, 0.53 height) in the card's unit square, gone by
    // 62 % of the way. Lines of equal colour are perpendicular in that unit
    // square, so on the real card the gradient's end point is worked out
    // from the stretched axis rather than taken as that corner.
    Shape {
        id: wash

        readonly property real unitX: 1 / Math.max(1, root.width) / 1.2809
        readonly property real unitY: 0.53 / Math.max(1, root.height) / 1.2809
        readonly property real lengthSquared: unitX * unitX + unitY * unitY

        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeWidth: -1
            fillGradient: LinearGradient {
                x1: 0
                y1: 0
                x2: wash.unitX / wash.lengthSquared
                y2: wash.unitY / wash.lengthSquared
                GradientStop { position: 0; color: root.HaloTheme.palette.accentTint }
                GradientStop { position: 0.62; color: "transparent" }
            }
            PathRectangle {
                width: root.width
                height: root.height
                radius: 10
            }
        }
    }

    Column {
        id: content

        width: parent.width

        Column {
            x: 18
            width: parent.width - 36
            topPadding: 18
            bottomPadding: 18

            Item {
                width: parent.width
                height: statusRow.height

                Row {
                    id: statusRow

                    spacing: 8

                    SourceStatusLine {
                        anchors.verticalCenter: parent.verticalCenter
                        kind: root.pick.statusKind || "cold"
                        label: root.pick.status || ""
                    }

                    AppText {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "·"
                        color: HaloTheme.palette.textQuaternary
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 14
                        textFormat: Text.PlainText
                    }

                    AppText {
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Best pick")
                        color: HaloTheme.palette.textTertiary
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 14
                        textFormat: Text.PlainText
                    }
                }

                // In the status line it must not push the line taller.
                SheetIconButton {
                    anchors.right: parent.right
                    anchors.rightMargin: -8
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: root.expanded ? "chevronUp" : "chevronDown"
                    tip: root.expanded ? qsTr("Hide details") : qsTr("Details")
                    Accessible.name: root.expanded ? qsTr("Hide source details") : qsTr("Show source details")
                    onClicked: root.toggleDetails()
                }
            }

            Row {
                topPadding: 14
                spacing: 14

                QualityMedal {
                    anchors.verticalCenter: parent.verticalCenter
                    plate: root.pick.plate || ""
                    tag: root.pick.tag || ""
                    finish: root.pick.finish || "plain"
                    size: QualityMedal.Size.Large
                }

                SourceMetaLine {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: text.length > 0
                    text: root.pick.meta || ""
                }
            }

            SourceMetaLine {
                id: pickFile

                width: parent.width
                topPadding: 10
                color: HaloTheme.palette.textQuaternary
                text: root.pick.file || ""

                HoverHandler {
                    id: fileHover
                }

                ToolTip {
                    visible: fileHover.hovered && pickFile.text.length > 0
                    text: pickFile.text
                }
            }

            Item {
                width: 1
                height: 16
            }

            // Play leads, Save takes the rest, about five to four.
            Row {
                width: parent.width
                spacing: 8

                T.AbstractButton {
                    id: playButton

                    readonly property color plate: {
                        const fill = HaloTheme.palette.accentFill
                        // Hover brightens the accent by 8 %, as the app's accent buttons do.
                        return hovered ? Qt.rgba(Math.min(1, fill.r * 1.08), Math.min(1, fill.g * 1.08),
                                                 Math.min(1, fill.b * 1.08), 1)
                                       : fill
                    }

                    width: (parent.width - 8) * 5 / 9
                    height: 44
                    focusPolicy: Qt.TabFocus
                    hoverEnabled: true
                    text: qsTr("Play")
                    Accessible.name: text
                    onClicked: root.play()

                    background: Rectangle {
                        radius: 6
                        color: playButton.plate

                        FocusRing {
                            controlRadius: 6
                            visible: playButton.visualFocus
                        }
                    }

                    contentItem: Item {
                        opacity: playButton.down ? 0.8 : 1

                        Row {
                            anchors.centerIn: parent
                            spacing: 8

                            Icon {
                                anchors.verticalCenter: parent.verticalCenter
                                name: "playSolid"
                                size: 15
                                color: HaloTheme.palette.onAccent
                            }

                            AppText {
                                anchors.verticalCenter: parent.verticalCenter
                                text: playButton.text
                                color: HaloTheme.palette.onAccent
                                font.family: HaloTheme.sansFamily
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                                textFormat: Text.PlainText
                                // Centred in the button, the line can start half way down a
                                // device pixel at 125%, which smears its horizontal strokes.
                                PixelAlign.enabled: true
                                PixelAlign.baseline: true
                            }
                        }
                    }
                }

                SourceSaveButton {
                    visible: (root.pick.url || "").length > 0
                    width: (parent.width - 8) * 4 / 9
                    prominent: true
                    saveState: root.saveState
                    onClicked: root.save()
                }
            }
        }

        Rectangle {
            visible: root.expanded
            width: parent.width
            height: visible ? pickDetails.height + 36 : 0
            color: HaloTheme.palette.subtleHover
            bottomLeftRadius: 10
            bottomRightRadius: 10

            Rectangle {
                width: parent.width
                height: PixelAlign.hairline
                PixelAlign.enabled: true
                color: HaloTheme.palette.divider
            }

            SourceDetailsPanel {
                id: pickDetails

                x: 18
                y: 18
                width: parent.width - 36
                source: root.pick
                showSave: false
                copied: root.copied
                onCopyClicked: what => root.copy(what)
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: 10
        color: "transparent"
        border.width: PixelAlign.grid.pixels(1)
        PixelAlign.enabled: true
        border.color: root.selected ? HaloTheme.palette.accent : HaloTheme.palette.infoStroke
    }
}
