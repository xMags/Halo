pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A titled strip that scrolls sideways, for the title page's panels. Unlike
// a shelf, its round arrows appear only when the strip is wider than the
// panel and dim at either end, and the edge with more to show fades out. A
// page moves one panel width less one card, so the last card seen stays as
// the anchor.
//
// The title page draws on its own art, so the colours here are properties
// it sets; the defaults suit an ordinary page.
Item {
    id: root

    required property string title
    /// A quiet mono note beside the title, such as a count.
    property string note: ""
    default property alias cards: strip.data
    /// Extra controls at the header's right, before the arrows.
    property alias pickers: pickerSlot.data

    property color ink: HaloTheme.palette.textPrimary
    property color noteInk: HaloTheme.palette.textTertiary
    property color pagerFill: HaloTheme.palette.controlFill
    property color pagerHover: HaloTheme.palette.controlHover
    property color pagerEdge: HaloTheme.palette.controlStroke

    readonly property real maxScroll: Math.max(0, flick.contentWidth - flick.width)
    readonly property bool overflowing: maxScroll > 1
    readonly property bool atStart: flick.contentX <= 1
    readonly property bool atEnd: flick.contentX >= maxScroll - 1

    function page(direction) {
        const distance = Math.max(flick.width - 160, 160)
        glide.to = Math.max(0, Math.min(flick.contentX + direction * distance, maxScroll))
        glide.restart()
    }

    /// Scrolls the card that has the keyboard focus fully into view, so Tab
    /// never lands on a card cut off at either edge.
    function revealFocused() {
        let card = root.Window.activeFocusItem
        // Only for the keyboard. A click focuses a card as well (the pointer
        // already chose what is in view, and a glide would fight a drag), and
        // so does a menu or sheet handing focus back as it closes, or the
        // window coming back to the front.
        const reason = (card as T.Control)?.focusReason
        if (reason !== Qt.TabFocusReason && reason !== Qt.BacktabFocusReason)
            return
        while (card && card.parent !== strip)
            card = card.parent
        if (!card)
            return
        let target = glide.running ? glide.to : flick.contentX
        if (card.x < target)
            target = card.x
        else if (card.x + card.width > target + flick.width)
            target = card.x + card.width - flick.width
        else
            return
        glide.to = Math.max(0, Math.min(target, maxScroll))
        glide.restart()
    }

    Connections {
        target: root.Window.window

        function onActiveFocusItemChanged() {
            root.revealFocused()
        }
    }

    implicitHeight: 32 + 16 + strip.implicitHeight + 10

    Item {
        id: head

        width: parent.width
        height: 32

        Row {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            spacing: 10

            Label {
                id: titleLabel

                text: root.title
                color: root.ink
                font.pixelSize: 17
                font.weight: Font.DemiBold
            }

            MonoLabel {
                anchors.baseline: titleLabel.baseline
                visible: root.note.length > 0
                text: root.note
                color: root.noteInk
            }
        }

        Row {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8

            Row {
                id: pickerSlot

                anchors.verticalCenter: parent.verticalCenter
                spacing: 8
            }

            Repeater {
                model: root.overflowing ? [-1, 1] : []

                Rectangle {
                    id: arrow

                    required property int modelData

                    readonly property bool usable: modelData < 0 ? !root.atStart : !root.atEnd

                    width: 32
                    height: 32
                    radius: 16
                    color: arrowHover.hovered && usable ? root.pagerHover : root.pagerFill
                    border.width: PixelAlign.grid.pixels(1)
                    PixelAlign.enabled: true
                    border.color: root.pagerEdge
                    opacity: usable ? 1 : 0.3
                    scale: arrowTap.pressed && usable ? 0.94 : 1

                    Accessible.role: Accessible.Button
                    Accessible.name: modelData < 0 ? qsTr("Scroll left") : qsTr("Scroll right")

                    Behavior on opacity {
                        NumberAnimation {
                            duration: 120
                        }
                    }
                    Behavior on scale {
                        NumberAnimation {
                            duration: 120
                        }
                    }

                    Icon {
                        anchors.centerIn: parent
                        name: arrow.modelData < 0 ? "chevronLeft" : "chevronRight"
                        size: 14
                        color: root.ink
                    }

                    HoverHandler {
                        id: arrowHover
                    }

                    TapHandler {
                        id: arrowTap

                        enabled: arrow.usable
                        onTapped: root.page(arrow.modelData)
                    }
                }
            }
        }
    }

    EdgeFade {
        y: 32 + 16
        width: parent.width
        height: strip.implicitHeight + 10
        fadeLeft: root.overflowing && !root.atStart ? 48 : 0
        fadeRight: root.overflowing && !root.atEnd ? 48 : 0

        Flickable {
            id: flick

            anchors.fill: parent
            contentWidth: strip.implicitWidth
            contentHeight: height
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds

            Row {
                id: strip

                y: 4
                spacing: 18
            }

            NumberAnimation {
                id: glide

                target: flick
                property: "contentX"
                duration: 320
                easing.type: Easing.OutCubic
            }
        }
    }
}
