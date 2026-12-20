import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A small label that names the control under the pointer. Declared inside
// that control; shown after a short rest.
T.ToolTip {
    id: control

    // A popup inherits its theme from the window, not from the item that
    // owns it, so it takes that item's scheme by hand.
    HaloTheme.scheme: parent ? parent.HaloTheme.scheme : HaloTheme.Dark

    x: parent ? Math.round((parent.width - implicitWidth) / 2) : 0
    y: parent ? parent.height + 6 : 0
    margins: 6
    horizontalPadding: 9
    verticalPadding: 6
    implicitWidth: contentItem.implicitWidth + leftPadding + rightPadding
    implicitHeight: contentItem.implicitHeight + topPadding + bottomPadding
    delay: 500
    closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutsideParent
                 | T.Popup.CloseOnReleaseOutsideParent

    contentItem: Label {
        text: control.text
        font.pixelSize: 12
        PixelAlign.enabled: true
        PixelAlign.baseline: true
    }

    background: FlyoutSurface {
        radius: 4
        shadowOffset: 4
        shadowBlur: 0.3
        shadowOpacity: 0.2
    }
}
