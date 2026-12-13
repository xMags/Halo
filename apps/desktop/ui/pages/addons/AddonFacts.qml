pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// Facts about an add-on in a framed list, a name on the left of each and its
// value on the right, the rows parted by hairlines.
Rectangle {
    id: root

    /// `[{ label, value }]`, in order.
    property var rows: []
    property real labelWidth: 140
    property real horizontalPadding: 14
    property real verticalPadding: 10
    property int fontSize: 12

    implicitHeight: list.implicitHeight
    radius: 10
    color: "transparent"
    border.width: PixelAlign.grid.pixels(1)
    border.color: HaloTheme.palette.cardStroke
    PixelAlign.enabled: true

    Column {
        id: list

        width: parent.width

        Repeater {
            model: root.rows

            delegate: Item {
                id: row

                required property var modelData
                required property int index

                width: list.width
                height: value.implicitHeight + 2 * root.verticalPadding

                Rectangle {
                    visible: row.index > 0
                    width: parent.width
                    height: PixelAlign.hairline
                    color: HaloTheme.palette.divider
                    PixelAlign.enabled: true
                }

                Label {
                    x: root.horizontalPadding
                    y: root.verticalPadding
                    width: root.labelWidth - 12
                    text: row.modelData.label
                    font.pixelSize: root.fontSize
                    color: HaloTheme.palette.textSecondary
                    elide: Text.ElideRight
                }

                Label {
                    id: value

                    x: root.horizontalPadding + root.labelWidth
                    y: root.verticalPadding
                    width: parent.width - x - root.horizontalPadding
                    text: row.modelData.value
                    font.pixelSize: root.fontSize
                    lineHeight: root.fontSize + 6
                    lineHeightMode: Text.FixedHeight
                    wrapMode: Text.Wrap
                }
            }
        }
    }
}
