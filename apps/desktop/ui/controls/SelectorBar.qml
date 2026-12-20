pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// Text tabs; the chosen one is marked by a short accent pill under it that
// grows out from its centre.
Item {
    id: root

    required property list<string> labels
    property int currentIndex: 0

    signal activated(int index)

    implicitWidth: row.implicitWidth
    implicitHeight: row.implicitHeight + 8

    Row {
        id: row

        y: 4

        Repeater {
            model: root.labels

            T.AbstractButton {
                id: tab

                required property int index
                required property string modelData

                readonly property bool chosen: index === root.currentIndex

                implicitWidth: label.implicitWidth + 24
                implicitHeight: 37
                hoverEnabled: true
                onClicked: root.activated(index)

                contentItem: Item {
                    Label {
                        id: label

                        x: 12
                        y: 10
                        height: 20
                        verticalAlignment: Text.AlignVCenter
                        text: tab.modelData
                        font.pixelSize: 14
                        color: {
                            if (tab.chosen)
                                return HaloTheme.palette.textPrimary
                            if (tab.down)
                                return HaloTheme.palette.textTertiary
                            return tab.hovered ? HaloTheme.palette.textSecondary
                                               : HaloTheme.palette.textPrimary
                        }
                        PixelAlign.enabled: true
                        PixelAlign.baseline: true
                    }

                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        width: 16
                        height: 3
                        radius: 1.5
                        color: HaloTheme.palette.accent
                        opacity: tab.chosen ? 1 : 0
                        scale: tab.chosen ? 1 : 0.25

                        Behavior on opacity {
                            NumberAnimation {
                                duration: 120
                                easing.type: Easing.OutQuad
                            }
                        }
                        Behavior on scale {
                            NumberAnimation {
                                duration: 300
                                easing.type: Easing.OutExpo
                            }
                        }
                    }
                }

                background: Item {
                    FocusRing {
                        visible: tab.visualFocus
                    }
                }
            }
        }
    }
}
