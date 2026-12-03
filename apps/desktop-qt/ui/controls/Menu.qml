import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A flyout of `MenuItem` rows. Declared inside its trigger, it hangs under
// the trigger's right edge; a press outside or Escape closes it. Rows are
// stretched to the menu's width.
T.Popup {
    id: control

    // A popup inherits its theme from the window, not from the item that
    // owns it, so it takes that item's scheme by hand: a menu opened from a
    // page that stays dark is dark too.
    HaloTheme.scheme: parent ? parent.HaloTheme.scheme : HaloTheme.Dark

    default property alias rows: column.data
    property real minimumWidth: 196

    // Under the trigger, right edges aligned.
    x: parent ? parent.width - width : 0
    y: parent ? parent.height + 4 : 0
    margins: 8
    padding: 4
    implicitWidth: Math.max(minimumWidth, column.implicitWidth + 8)
    implicitHeight: column.implicitHeight + 8
    closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutsideParent
    focus: true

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

        onWidthChanged: control.stretchRows()
        onChildrenChanged: control.stretchRows()
    }

    background: FlyoutSurface {
        shadowOffset: 12
        shadowBlur: 0.7
        shadowOpacity: 0.34
    }

    function stretchRows() {
        for (let i = 0; i < column.children.length; ++i)
            column.children[i].width = column.width
    }
}
