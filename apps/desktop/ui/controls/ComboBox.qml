pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A drop-down choice. Closed, a box with the value and a small chevron;
// open, a list drawn over the box so the chosen item sits where the value
// was, slid back inside the window when that would run off it.
//
// Keys: closed, Up/Down/Home/End change the value and Enter, Space, F4 or
// Alt+Down open the list; open, the arrows move the highlight, Enter or
// Space commits it, Escape or Tab closes without changing anything.
T.AbstractButton {
    id: control

    required property list<string> labels
    property int currentIndex: 0

    /// The user chose another item. The owner updates `currentIndex`.
    signal activated(int index)

    /// Item pitch in the open list: 32 px rows with 2 px margins.
    readonly property int itemPitch: 36
    /// Border, the list's 4 px inset and the first row's top margin.
    readonly property int firstItemTop: 7
    readonly property int lastIndex: labels.length - 1

    function commit(index) {
        if (index >= 0 && index <= lastIndex && index !== currentIndex)
            activated(index)
    }

    function openList() {
        popup.highlight = currentIndex
        popup.open()
    }

    function closeList() {
        popup.close()
    }

    implicitWidth: 148
    implicitHeight: 32
    hoverEnabled: true
    onClicked: popup.opened ? popup.close() : openList()

    Keys.onPressed: event => {
        let handled = true
        if (event.key === Qt.Key_F4
                || (event.key === Qt.Key_Down && (event.modifiers & Qt.AltModifier))
                || event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
            openList()
        else if (event.key === Qt.Key_Down)
            commit(Math.min(lastIndex, currentIndex + 1))
        else if (event.key === Qt.Key_Up)
            commit(Math.max(0, currentIndex - 1))
        else if (event.key === Qt.Key_Home)
            commit(0)
        else if (event.key === Qt.Key_End)
            commit(lastIndex)
        else
            handled = false
        event.accepted = handled
    }

    contentItem: Item {
        Label {
            anchors.left: parent.left
            anchors.leftMargin: 11
            anchors.right: chevron.left
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            elide: Text.ElideRight
            text: control.currentIndex >= 0 && control.currentIndex <= control.lastIndex
                  ? control.labels[control.currentIndex] : ""
            PixelAlign.enabled: true
            PixelAlign.baseline: true
        }

        Icon {
            id: chevron

            anchors.right: parent.right
            anchors.rightMargin: 13
            anchors.verticalCenter: parent.verticalCenter
            name: "chevronDown"
            size: 12
            color: HaloTheme.palette.textSecondary
        }
    }

    background: Surface {
        fill: control.down ? HaloTheme.palette.controlFillDisabled
                           : (control.hovered ? HaloTheme.palette.controlHover
                                              : HaloTheme.palette.controlFill)
        stroke: HaloTheme.palette.controlStroke

        FocusRing {
            visible: control.visualFocus
        }
    }

    T.Popup {
        id: popup

        property int highlight: 0
        // A popup inherits its theme from the window, not from the item
        // that owns it, so it takes the box's scheme by hand.
        HaloTheme.scheme: control.HaloTheme.scheme


        y: -(control.firstItemTop + control.currentIndex * control.itemPitch)
        width: Math.max(control.width, list.contentItem.childrenRect.width)
        height: Math.min(360, control.labels.length * control.itemPitch + 10)
        margins: 8
        padding: 0
        topPadding: 5
        bottomPadding: 5
        focus: true
        closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutsideParent

        onOpened: {
            list.positionViewAtIndex(control.currentIndex, ListView.Contain)
            list.forceActiveFocus()
        }

        enter: Transition {
            NumberAnimation {
                property: "opacity"
                from: 0
                to: 1
                duration: 120
                easing.type: Easing.OutQuad
            }
        }

        contentItem: ListView {
            id: list

            clip: true
            model: control.labels
            boundsBehavior: Flickable.StopAtBounds
            focus: true

            Keys.onPressed: event => {
                let handled = true
                if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) {
                    popup.close()
                } else if (event.key === Qt.Key_Down) {
                    popup.highlight = Math.min(control.lastIndex, popup.highlight + 1)
                } else if (event.key === Qt.Key_Up) {
                    popup.highlight = Math.max(0, popup.highlight - 1)
                } else if (event.key === Qt.Key_Home) {
                    popup.highlight = 0
                } else if (event.key === Qt.Key_End) {
                    popup.highlight = control.lastIndex
                } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter
                           || event.key === Qt.Key_Space) {
                    control.commit(popup.highlight)
                    popup.close()
                } else {
                    handled = false
                }
                if (handled)
                    list.positionViewAtIndex(popup.highlight, ListView.Contain)
                event.accepted = handled
            }

            delegate: Item {
                id: row

                required property int index
                required property string modelData

                readonly property bool chosen: index === control.currentIndex

                width: list.width
                height: control.itemPitch
                implicitWidth: rowLabel.implicitWidth + 32

                Rectangle {
                    x: 5
                    y: 2
                    width: parent.width - 10
                    height: 32
                    radius: 3
                    color: {
                        if (row.chosen)
                            return rowHover.hovered ? HaloTheme.palette.subtlePressed
                                                    : HaloTheme.palette.subtleHover
                        return rowHover.hovered || row.index === popup.highlight
                                ? HaloTheme.palette.subtleHover : "transparent"
                    }

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 3
                        height: 16
                        radius: 1.5
                        color: HaloTheme.palette.accentFill
                        visible: row.chosen
                    }

                    Label {
                        id: rowLabel

                        x: 11
                        y: 5
                        width: parent.width - 22
                        height: 20
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                        text: row.modelData
                        PixelAlign.enabled: true
                        PixelAlign.baseline: true
                    }
                }

                HoverHandler {
                    id: rowHover

                    onHoveredChanged: {
                        if (hovered)
                            popup.highlight = row.index
                    }
                }

                TapHandler {
                    onTapped: {
                        control.commit(row.index)
                        popup.close()
                        control.forceActiveFocus()
                    }
                }
            }
        }

        background: FlyoutSurface {
            shadowBlur: 0.4
            shadowOpacity: 0.26
        }
    }
}
