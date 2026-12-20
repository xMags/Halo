pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A row of equal choices in the Playback panel, one of them set: the panel's
// tabs, and the outline and font of the subtitles. Disabled, the choices grey
// out but the set one stays marked, so the saved setting is still readable.
Rectangle {
    id: root

    property var labels: []
    property int currentIndex: 0
    property int fontSize: 15

    signal activated(int index)

    implicitHeight: 3 + 30 + 3
    radius: 5
    color: Qt.rgba(1, 1, 1, 0.06)
    border.width: PixelAlign.grid.pixels(1)
    PixelAlign.enabled: true
    border.color: Qt.rgba(1, 1, 1, 0.08)

    Row {
        x: 3
        y: 3
        width: parent.width - 6
        height: parent.height - 6

        Repeater {
            model: root.labels

            T.AbstractButton {
                id: choice

                required property string modelData
                required property int index
                readonly property bool current: index === root.currentIndex

                width: parent.width / Math.max(1, root.labels.length)
                height: parent.height
                hoverEnabled: true
                focusPolicy: Qt.TabFocus
                Accessible.name: modelData
                Accessible.checkable: true
                Accessible.checked: current
                opacity: root.enabled ? 1 : 0.45
                onClicked: root.activated(index)

                background: Rectangle {
                    radius: 3
                    color: choice.current ? Qt.rgba(1, 1, 1, 0.1)
                                          : (choice.hovered && root.enabled ? Qt.rgba(1, 1, 1, 0.04) : "transparent")

                    FocusRing {
                        controlRadius: 3
                        visible: choice.visualFocus
                    }
                }

                contentItem: AppText {
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    text: choice.modelData
                    textFormat: Text.PlainText
                    color: choice.current ? "#ffffff" : Qt.rgba(1, 1, 1, 0.56)
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: root.fontSize
                    font.weight: choice.current ? Font.DemiBold : Font.Normal
                    PixelAlign.enabled: true
                    PixelAlign.baseline: true
                }
            }
        }
    }
}
