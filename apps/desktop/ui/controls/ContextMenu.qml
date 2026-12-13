pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.Ui

// The right-click menu. One instance serves a whole window: call `openAt`
// with the pointer's position in the window and the entries to show.
//
// An entry is `{ label, icon, danger, enabled, action }` (`enabled` true
// when left out), or `{ separator: true }`.
// Separators may be emitted freely: leading, trailing and doubled ones are
// dropped.
T.Popup {
    id: control

    property var entries: []
    /// Opened from the keyboard: the first row takes focus.
    property bool fromKeyboard: false

    /// How close the menu may come to the window's edge.
    readonly property real edgeMargin: 8

    padding: 4
    // As wide as the widest row wants: the rows themselves are stretched to
    // the menu, so the column's own width would only ever report the menu's.
    readonly property real widestRow: {
        let widest = 0
        for (const child of column.children)
            widest = Math.max(widest, child.implicitWidth)
        return widest
    }
    implicitWidth: Math.min(320, Math.max(196, widestRow + 8))
    implicitHeight: column.implicitHeight + 8
    closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutside
    focus: true

    function tidy(list) {
        const result = []
        for (const entry of list) {
            if (entry.separator && (result.length === 0 || result[result.length - 1].separator))
                continue
            result.push(entry)
        }
        if (result.length > 0 && result[result.length - 1].separator)
            result.pop()
        return result
    }

    // Down and to the right of the anchor; flipped to the anchor's other
    // side on an axis where it would run past the window; pushed back inside
    // when it fits on neither side.
    function placeOnAxis(anchor, extent, available) {
        const limit = available - edgeMargin
        if (anchor + extent <= limit)
            return anchor
        const flipped = anchor - extent
        if (flipped >= edgeMargin)
            return flipped
        return Math.max(edgeMargin, limit - extent)
    }

    /// `anchorX`, `anchorY`: in the coordinates of the window's content.
    function openAt(anchorX, anchorY, list, keyboard) {
        close()
        const tidied = tidy(list)
        if (tidied.length === 0)
            return
        entries = tidied
        fromKeyboard = keyboard === true
        const host = T.Overlay.overlay
        x = placeOnAxis(anchorX, implicitWidth, host ? host.width : anchorX + implicitWidth + 8)
        y = placeOnAxis(anchorY, implicitHeight, host ? host.height : anchorY + implicitHeight + 8)
        open()
    }

    function moveFocus(key) {
        // Each row sits in its slot's Loader; separators are skipped.
        const rows = []
        for (let i = 0; i < column.children.length; ++i) {
            const item = column.children[i].item
            if (item instanceof MenuItem)
                rows.push(item)
        }
        if (rows.length === 0)
            return
        let index = rows.findIndex(row => row.activeFocus)
        const last = rows.length - 1
        if (key === Qt.Key_Home)
            index = 0
        else if (key === Qt.Key_End)
            index = last
        else if (key === Qt.Key_Down)
            index = index >= last ? 0 : index + 1
        else
            index = index <= 0 ? last : index - 1
        rows[index].forceActiveFocus(Qt.TabFocusReason)
    }

    onOpened: {
        if (fromKeyboard)
            moveFocus(Qt.Key_Home)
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

    contentItem: Column {
        id: column

        focus: true
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) {
                control.close()
                event.accepted = true
                return
            }
            if (event.key === Qt.Key_Down || event.key === Qt.Key_Up
                    || event.key === Qt.Key_Home || event.key === Qt.Key_End) {
                control.moveFocus(event.key)
                event.accepted = true
            }
        }

        Repeater {
            model: control.entries

            Loader {
                id: slot

                required property var modelData

                width: column.width
                sourceComponent: slot.modelData.separator ? separator : row

                Component {
                    id: separator

                    MenuSeparator {}
                }

                Component {
                    id: row

                    MenuItem {
                        text: slot.modelData.label
                        iconName: slot.modelData.icon ?? ""
                        danger: slot.modelData.danger === true
                        enabled: slot.modelData.enabled !== false
                        gap: 12
                        onClicked: {
                            const action = slot.modelData.action
                            control.close()
                            if (action)
                                action()
                        }
                    }
                }
            }
        }
    }

    background: FlyoutSurface {
        shadowOffset: 12
        shadowBlur: 0.7
        shadowOpacity: 0.34
    }
}
