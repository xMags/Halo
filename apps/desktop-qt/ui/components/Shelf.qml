import QtQuick
import Halo.Ui

// A horizontal shelf: a header, then a strip of cards that scrolls
// sideways. The chevrons are always drawn, so the header does not jitter as
// a catalog resolves; the one pointing at an end already in view is
// disabled. Edges that still hide cards fade out. The page's own vertical
// scrolling is left alone.
//
// Cards go in as children. `action` items sit before the chevrons.
Item {
    id: root

    required property string title
    /// The mono line beside the title: the owning add-on, or a count.
    property string source: ""
    default property alias cards: strip.data
    property alias action: actionSlot.data

    /// Gap between cards.
    readonly property real gap: 14
    /// Sub-pixel slack: a strip scrolled to its end can stop a little short.
    readonly property real edgeSlack: 1
    readonly property bool atStart: flick.contentX <= edgeSlack
    readonly property bool atEnd: flick.contentX + flick.width >= flick.contentWidth - edgeSlack

    // Pages by the whole cards that fit, landing on a card boundary, so a
    // click never leaves half a card at either edge.
    function page(direction) {
        if (strip.children.length === 0)
            return
        const step = strip.children[0].width + gap
        if (step <= 0)
            return
        const perPage = Math.max(1, Math.floor((flick.width + gap) / step))
        const target = (Math.round(flick.contentX / step) + direction * perPage) * step
        glide.to = Math.max(0, Math.min(target, flick.contentWidth - flick.width))
        glide.restart()
    }

    implicitHeight: head.height + 12 + strip.implicitHeight + 4

    Item {
        id: head

        width: parent.width
        height: 28

        Label {
            id: titleLabel

            anchors.bottom: parent.bottom
            width: Math.min(implicitWidth, parent.width - buttons.width - sourceLabel.width - 20)
            elide: Text.ElideRight
            text: root.title
            font.pixelSize: 20
            font.weight: Font.DemiBold
        }

        MonoLabel {
            id: sourceLabel

            anchors.left: titleLabel.right
            anchors.leftMargin: 10
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 2
            visible: root.source.length > 0
            text: root.source
        }

        Row {
            id: buttons

            anchors.right: parent.right
            anchors.bottom: parent.bottom
            spacing: 6

            Row {
                id: actionSlot

                anchors.verticalCenter: parent.verticalCenter
                rightPadding: children.length > 0 ? 2 : 0
            }

            IconButton {
                controlSize: 28
                iconSize: 14
                iconName: "chevronLeft"
                quiet: true
                enabled: !root.atStart
                opacity: enabled ? 1 : 0.4
                Accessible.name: qsTr("Scroll left")
                onClicked: root.page(-1)
            }

            IconButton {
                controlSize: 28
                iconSize: 14
                iconName: "chevronRight"
                quiet: true
                enabled: !root.atEnd
                opacity: enabled ? 1 : 0.4
                Accessible.name: qsTr("Scroll right")
                onClicked: root.page(1)
            }
        }
    }

    // 4 px taller than the cards at the top: the band they lift into when
    // hovered, pulled up so it does not widen the gap under the header.
    EdgeFade {
        y: head.height + 12 - 4
        width: parent.width
        height: strip.implicitHeight + 8
        fadeLeft: root.atStart ? 0 : 12
        fadeRight: root.atEnd ? 0 : 12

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
                spacing: root.gap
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
