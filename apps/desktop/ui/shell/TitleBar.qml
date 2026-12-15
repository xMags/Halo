import QtQuick
import Halo.App
import Halo.Ui

// The app-drawn title bar, 32 px: the brand at the left, the window buttons
// inside the 138 px the design keeps for them at the right (or at the left,
// before the brand, where the desktop puts them there), and everything
// between a handle to move the window by. Shown only where the platform
// leaves the title bar to the app.
//
// The bar is transparent: what is behind it (the shell's ground, or the
// player's own dark bar) is the page's business. A page that is dark in
// both themes pins this bar's scheme, so its ink does not vanish.
Item {
    id: root

    required property AppWindow windowFrame
    /// Hides the brand, for pages that draw their own.
    property bool showBrand: true
    /// Offers the restart into a downloaded update, beside the window
    /// buttons; none where the bar has no room for it (the player).
    property Updates updates: null

    implicitHeight: HaloTheme.titleBarHeight

    // Moves the window; a double click maximises or restores it.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onPressed: mouse => {
            if (mouse.button === Qt.RightButton)
                root.windowFrame.showSystemMenu()
            else
                root.windowFrame.startMove()
        }
        onDoubleClicked: mouse => {
            if (mouse.button === Qt.LeftButton)
                root.windowFrame.toggleMaximized()
        }
    }

    // The window's own top resize border lies under this bar.
    MouseArea {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 4
        visible: !root.windowFrame.maximized
        cursorShape: Qt.SizeVerCursor
        onPressed: root.windowFrame.startResize(Qt.TopEdge)
    }

    Row {
        x: (root.windowFrame.captionButtonsLeading ? windowButtons.width : 0) + 12
        anchors.verticalCenter: parent.verticalCenter
        spacing: 10
        visible: root.showBrand

        HaloMark {
            anchors.verticalCenter: parent.verticalCenter
            size: 16
        }

        Label {
            anchors.verticalCenter: parent.verticalCenter
            text: "Halo"
            font.pixelSize: 14
            color: HaloTheme.palette.textSecondary
        }
    }

    Button {
        objectName: "restartToUpdate"
        anchors.right: root.windowFrame.captionButtonsLeading ? parent.right : windowButtons.left
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        visible: root.updates !== null
                 && (root.updates.state === Updates.Ready || root.updates.state === Updates.RestartFailed)
        kind: Button.Kind.OutlineAccent
        controlHeight: 28
        iconName: "retry"
        iconSize: 14
        text: qsTr("Restart to update")
        onClicked: root.updates.restartToUpdate()
    }

    WindowButtons {
        id: windowButtons

        x: root.windowFrame.captionButtonsLeading ? 0 : parent.width - width
        height: parent.height
        windowFrame: root.windowFrame
    }
}
