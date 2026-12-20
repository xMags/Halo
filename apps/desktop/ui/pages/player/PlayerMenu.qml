import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A menu of the player's control row, opened above its button: glass, a
// title row (with a way back, or an action at its right), then the menu's
// own rows, which scroll once the menu reaches `maxHeight`. Up and Down move
// between the rows, and the keys the player takes for itself (the arrows,
// Space) stay with the menu while it has the focus. Escape is the player's:
// it closes the menu.
FocusScope {
    id: root

    property Item backdrop: null
    property string title: ""
    /// A back arrow before the title, for a menu's second page.
    property bool canGoBack: false
    /// A text button at the right of the title row; none when empty.
    property string actionText: ""
    /// Letters typed in the menu are its own (it finds a row by name), not
    /// the player's keys.
    property bool typeAhead: false
    /// The tallest the menu grows; past it the rows scroll.
    property real maxHeight: 480
    default property alias content: body.data

    signal backRequested()
    signal actionRequested()
    /// The pointer or a key was used in the menu, so the controls stay.
    signal poked()

    /// Closes what is open inside the menu (a list, a second page): false
    /// when nothing was, so the menu itself closes.
    function peel() {
        return false
    }

    /// Brings `item`, a row of the menu, fully into view.
    function reveal(item) {
        if (!item)
            return
        const top = item.mapToItem(body, 0, 0).y
        const bottom = top + item.height
        if (top < flick.contentY)
            flick.contentY = Math.max(0, top - 8)
        else if (bottom > flick.contentY + flick.height)
            flick.contentY = Math.min(flick.contentHeight - flick.height, bottom - flick.height + 8)
    }

    /// Moves the focus to the next (or previous) row of the menu.
    function step(forward) {
        const from = root.Window.activeFocusItem
        let next = from ? from.nextItemInFocusChain(forward) : null
        if (!next || !root.holds(next))
            return
        next.forceActiveFocus(forward ? Qt.TabFocusReason : Qt.BacktabFocusReason)
        root.reveal(next)
    }

    function holds(item) {
        for (let parentItem = item; parentItem; parentItem = parentItem.parent) {
            if (parentItem === root)
                return true
        }
        return false
    }

    implicitWidth: 340
    implicitHeight: Math.min(root.maxHeight, header.height + body.implicitHeight + 10)

    Keys.onShortcutOverride: event => {
        const keys = [Qt.Key_Up, Qt.Key_Down, Qt.Key_Left, Qt.Key_Right, Qt.Key_Space,
                      Qt.Key_Return, Qt.Key_Enter, Qt.Key_Home, Qt.Key_End]
        event.accepted = keys.indexOf(event.key) >= 0
                         || root.typeAhead && event.text.length === 1 && event.text.trim().length === 1
    }
    Keys.onUpPressed: { root.poked(); root.step(false) }
    Keys.onDownPressed: { root.poked(); root.step(true) }

    Glass {
        anchors.fill: parent
        radius: 14
        backdrop: root.backdrop
        blurRadius: 28
        ground: "black"
        fill: Qt.rgba(20 / 255, 21 / 255, 27 / 255, 0.86)
        edge: Qt.rgba(1, 1, 1, 0.12)
        shine: Qt.rgba(1, 1, 1, 0.06)
        tinted: true
    }

    // Keeps clicks in the menu from reaching the picture under it.
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        onPositionChanged: root.poked()
        onWheel: wheel => wheel.accepted = true
    }

    Item {
        id: header

        width: parent.width
        height: 48

        T.AbstractButton {
            id: back

            x: 8
            anchors.verticalCenter: parent.verticalCenter
            visible: root.canGoBack
            width: 32
            height: 32
            hoverEnabled: true
            focusPolicy: Qt.TabFocus
            Accessible.name: qsTr("Back")
            onClicked: root.backRequested()

            background: Rectangle {
                radius: 6
                color: back.hovered ? Qt.rgba(1, 1, 1, 0.1) : "transparent"

                FocusRing {
                    controlRadius: 6
                    visible: back.visualFocus
                }
            }

            contentItem: Item {
                Icon {
                    anchors.centerIn: parent
                    set: "player"
                    name: "chevronLeft"
                    size: 14
                    color: "#ffffff"
                }
            }
        }

        AppText {
            x: root.canGoBack ? back.x + back.width + 4 : 18
            anchors.verticalCenter: parent.verticalCenter
            width: (action.visible ? action.x - 8 : parent.width - 18) - x
            elide: Text.ElideRight
            text: root.title
            textFormat: Text.PlainText
            color: "#ffffff"
            font.family: HaloTheme.sansFamily
            font.pixelSize: 15
            font.weight: Font.DemiBold
        }

        T.AbstractButton {
            id: action

            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            visible: root.actionText.length > 0
            implicitWidth: implicitContentWidth + leftPadding + rightPadding
            height: 32
            leftPadding: 10
            rightPadding: 10
            hoverEnabled: true
            focusPolicy: Qt.TabFocus
            Accessible.name: root.actionText
            onClicked: root.actionRequested()

            background: Rectangle {
                radius: 6
                color: action.hovered ? Qt.rgba(1, 1, 1, 0.1) : "transparent"

                FocusRing {
                    controlRadius: 6
                    visible: action.visualFocus
                }
            }

            contentItem: AppText {
                verticalAlignment: Text.AlignVCenter
                text: root.actionText
                textFormat: Text.PlainText
                color: "#60cdff"
                font.family: HaloTheme.sansFamily
                font.pixelSize: 13
                font.weight: Font.DemiBold
                PixelAlign.enabled: true
                PixelAlign.baseline: true
            }
        }
    }

    Flickable {
        id: flick

        y: header.height
        width: parent.width
        height: parent.height - header.height - 6
        contentHeight: body.implicitHeight + 4
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        interactive: contentHeight > height

        Column {
            id: body

            x: 8
            width: flick.width - 16
        }
    }

    // A thin bar that says the rows go on past the menu's edge.
    Rectangle {
        visible: flick.interactive
        x: parent.width - 5
        y: flick.y + flick.visibleArea.yPosition * flick.height
        width: 3
        height: Math.max(24, flick.visibleArea.heightRatio * flick.height)
        radius: 1.5
        color: Qt.rgba(1, 1, 1, 0.28)
    }
}
