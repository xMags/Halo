pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// Facts the add-on sends, as a quiet two-column list on glass (`AboutPanel`):
// the label at the left, the value right-aligned, hairlines between rows.
// Beside the cast it takes the cast panel's height and scrolls inside.
Glass {
    id: root

    required property DetailPalette colors
    required property DetailModel model
    /// Set when the panel sits beside the cast and takes its height.
    property bool fixedHeight: false

    implicitHeight: list.implicitHeight + 20 + 32 + 22
    fill: colors.glassFill
    edge: colors.glassEdge
    shine: colors.glassShine
    shadowColor: colors.glassShadow

    AppText {
        id: heading

        x: 22
        y: 20
        height: 32
        verticalAlignment: Text.AlignVCenter
        text: qsTr("About")
        color: root.colors.ink
        font.family: HaloTheme.sansFamily
        font.pixelSize: 17
        font.weight: Font.DemiBold
        textFormat: Text.PlainText
    }

    Flickable {
        x: 22
        y: heading.y + heading.height
        width: parent.width - 44
        height: root.fixedHeight ? parent.height - y - 22 : list.implicitHeight
        contentHeight: list.implicitHeight
        interactive: root.fixedHeight && contentHeight > height
        clip: root.fixedHeight
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: list

            width: parent.width
            topPadding: 8

            Repeater {
                model: root.model.about

                Item {
                    id: aboutRow

                    required property var modelData
                    required property int index
                    readonly property bool last: index === root.model.about.length - 1

                    width: list.width
                    height: Math.max(label.implicitHeight, value.implicitHeight) + (last ? 12 : 24)

                    AppText {
                        id: label

                        y: 12
                        text: aboutRow.modelData.label
                        color: root.colors.ink50
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 14
                        textFormat: Text.PlainText
                    }

                    AppText {
                        id: value

                        y: 12
                        anchors.right: parent.right
                        width: Math.min(implicitWidth, parent.width * 0.66, parent.width - label.implicitWidth - 24)
                        horizontalAlignment: Text.AlignRight
                        wrapMode: Text.Wrap
                        // CSS line-height 1.45, which multiplies the size, not the font's own spacing.
                        lineHeightMode: Text.FixedHeight
                        lineHeight: Math.round(font.pixelSize * 1.45)
                        text: aboutRow.modelData.value
                        color: root.colors.ink
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 14
                        textFormat: Text.PlainText
                    }

                    Rectangle {
                        visible: !aboutRow.last
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: PixelAlign.hairline
                        PixelAlign.enabled: true
                        color: root.colors.glassLine
                    }
                }
            }
        }
    }
}
