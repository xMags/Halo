import QtQuick
import Halo.Ui

// One titled group of the gallery.
Column {
    id: root

    required property string title
    default property alias content: body.data

    spacing: 12

    Kicker {
        text: root.title
    }

    Flow {
        id: body

        width: root.width
        spacing: 12
    }
}
