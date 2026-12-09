import QtQuick
import Halo.App
import Halo.Ui

// A boxed group in the Playback panel: a faint fill and hairline around one
// setting and its note. Children stack in a column inside the padding.
Rectangle {
    id: root

    default property alias content: column.data
    property alias spacing: column.spacing

    implicitHeight: column.implicitHeight + 28
    radius: 10
    color: Qt.rgba(1, 1, 1, 0.05)
    border.width: PixelAlign.grid.pixels(1)
    PixelAlign.enabled: true
    border.color: Qt.rgba(1, 1, 1, 0.08)

    Column {
        id: column

        x: 14
        y: 14
        width: parent.width - 28
        spacing: 3
    }
}
