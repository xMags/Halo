pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A row of mutually exclusive choices. The standard look is a tray with the
// chosen segment raised; `pills` draws separate 30 px pills, the chosen one
// in the accent wash.
Item {
    id: root

    required property list<string> labels
    /// Optional small counts shown after each label; empty for none.
    property list<string> counts: []
    property int currentIndex: 0
    property bool compact: false
    property bool pills: false

    signal activated(int index)

    implicitWidth: row.implicitWidth + 2 * row.x
    implicitHeight: row.implicitHeight + 2 * row.y

    Surface {
        anchors.fill: parent
        visible: !root.pills
        radius: 5
        fill: HaloTheme.palette.controlFill
        stroke: HaloTheme.palette.controlStroke
    }

    Row {
        id: row

        x: root.pills ? 0 : 4
        y: root.pills ? 0 : 4

        Repeater {
            model: root.labels

            T.AbstractButton {
                id: segment

                required property int index
                required property string modelData

                readonly property bool chosen: index === root.currentIndex

                implicitWidth: content.implicitWidth + leftPadding + rightPadding
                implicitHeight: root.pills ? 30
                                           : content.implicitHeight + topPadding + bottomPadding
                horizontalPadding: root.compact || root.pills ? 12 : 16
                verticalPadding: root.pills ? 0 : (root.compact ? 4 : 5)
                hoverEnabled: true
                opacity: root.pills && down ? 0.7 : 1
                onClicked: root.activated(index)

                contentItem: Row {
                    id: content

                    spacing: 7

                    Label {
                        anchors.verticalCenter: parent.verticalCenter
                        text: segment.modelData
                        font.pixelSize: root.compact || root.pills ? 13 : 15
                        font.weight: segment.chosen && !root.pills ? Font.DemiBold : Font.Normal
                        color: {
                            if (!segment.chosen)
                                return HaloTheme.palette.textTertiary
                            return root.pills ? HaloTheme.palette.accent
                                              : HaloTheme.palette.textPrimary
                        }
                        PixelAlign.enabled: true
                        PixelAlign.baseline: true
                    }

                    MonoLabel {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: segment.index < root.counts.length
                        text: segment.index < root.counts.length ? root.counts[segment.index] : ""
                        color: HaloTheme.palette.textQuaternary
                        PixelAlign.enabled: true
                        PixelAlign.baseline: true
                    }
                }

                background: Surface {
                    radius: root.pills ? 4 : 3
                    fill: {
                        const palette = HaloTheme.palette
                        if (root.pills) {
                            if (segment.chosen)
                                return palette.accentTint
                            return segment.hovered ? palette.subtleHover : "transparent"
                        }
                        return segment.chosen ? palette.controlHover : "transparent"
                    }
                    stroke: root.pills && segment.chosen ? HaloTheme.palette.infoStroke
                                                         : "transparent"

                    FocusRing {
                        visible: segment.visualFocus
                    }
                }
            }
        }
    }
}
