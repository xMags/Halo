pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// The Chapters menu: the file's chapters with the time each starts at,
// opened at the one playing. Choosing one goes there.
PlayerMenu {
    id: root

    required property PlayerChapters chapters
    /// Where playback is, in seconds.
    required property double position
    /// Writes seconds as the seek bar does.
    required property var formatTime

    signal chapterChosen(double seconds)

    readonly property int current: chapters.chapters.length > 0 ? chapters.indexAt(position) : -1

    /// Starts the arrow keys at the chapter playing, and shows it.
    function focusCurrent() {
        const row = rows.itemAt(Math.max(0, root.current))
        if (!row)
            return
        row.forceActiveFocus(Qt.OtherFocusReason)
        root.reveal(row)
    }

    title: qsTr("Chapters")

    // Once the rows are laid out and the menu has its height.
    Component.onCompleted: Qt.callLater(root.focusCurrent)

    Column {
        width: parent.width

        Repeater {
            id: rows

            model: root.chapters.chapters

            MenuRow {
                required property var modelData
                required property int index

                width: parent.width
                title: modelData.title
                badge: root.formatTime(modelData.start)
                active: index === root.current
                onClicked: root.chapterChosen(modelData.start)
            }
        }
    }
}
