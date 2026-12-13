import QtQuick
import QtQuick.Templates as T
import Halo.App

// A vertical scrollbar for a page: a quiet 3 px pill at the right edge that
// widens to 6 px and brightens under the pointer or while dragged. Clicking
// the empty track pages towards the click. Shown only when the content is
// taller than the view.
//
// Attach it to a Flickable: `T.ScrollBar.vertical: ScrollBar {}`.
T.ScrollBar {
    id: control

    readonly property bool wide: control.hovered || control.pressed

    orientation: Qt.Vertical
    policy: T.ScrollBar.AsNeeded
    visible: control.size < 1
    hoverEnabled: true
    minimumSize: 0.06
    implicitWidth: 14
    implicitHeight: 100
    padding: 3

    contentItem: Item {
        implicitWidth: 6

        Rectangle {
            anchors.right: parent.right
            anchors.rightMargin: control.wide ? 0 : 1
            height: parent.height
            width: control.wide ? 6 : 3
            radius: width / 2
            color: HaloTheme.palette.textPrimary
            opacity: control.pressed ? 0.62 : control.wide ? 0.5 : 0.28

            Behavior on width {
                NumberAnimation {
                    duration: 120
                    easing.type: Easing.OutCubic
                }
            }

            Behavior on opacity {
                NumberAnimation {
                    duration: 120
                }
            }
        }
    }
}
