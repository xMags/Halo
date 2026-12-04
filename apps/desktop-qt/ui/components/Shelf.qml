import QtQuick
import Halo.Ui

// A horizontal shelf: a header, then a strip of cards that scrolls
// sideways. The chevrons are always drawn, so the header does not jitter as
// a catalog resolves; the one pointing at an end already in view is
// disabled. The page's own vertical scrolling is left alone.
//
// A whole number of cards fills the strip exactly, so none is ever cut at
// its edge: `minimumCardWidth` is the layout step's card width, and the
// cards stretch from it until one more would fit. The strip moves by its
// chevrons only, a page of whole cards at a time, so it always rests on a
// card boundary; a drag or a sideways wheel would leave half a card.
//
// Cards come from `model` through `delegate`, all `cardWidth` wide. Only the
// cards in view (and a few beside them) exist: a catalog can hold a hundred
// titles, and every card alive holds its decoded poster and its layers.
// `action` items sit before the chevrons.
Item {
    id: root

    required property string title
    /// The mono line beside the title: the owning add-on, or a count.
    property string source: ""
    property alias model: strip.model
    property alias delegate: strip.delegate
    /// The narrowest a card may be: the layout step's card width.
    required property real minimumCardWidth
    /// Every card's width: the strip's width shared by the whole cards that
    /// fit at `minimumCardWidth` or wider.
    readonly property real cardWidth: {
        const minimum = minimumCardWidth
        const span = strip.width
        if (!(minimum > 0) || span < minimum)
            return minimum
        // The tolerance keeps a strip sized to hold exactly n cards from
        // reading as n - 1 through rounding in the division.
        const count = Math.max(1, Math.floor((span + gap) / (minimum + gap) + 1e-6))
        return (span - (count - 1) * gap) / count
    }
    /// Every card's height: the strip keeps it while the model is empty, so
    /// a shelf whose cards are released keeps its place on the page.
    required property real cardHeight
    /// How far the strip is scrolled, to keep while its cards are released.
    property alias contentX: strip.contentX
    property alias action: actionSlot.data

    /// Gap between cards.
    readonly property real gap: 14
    /// Sub-pixel slack: a strip scrolled to its end can stop a little short.
    readonly property real edgeSlack: 1
    readonly property bool atStart: strip.contentX - strip.originX <= edgeSlack
    readonly property bool atEnd: strip.contentX - strip.originX + strip.width >= strip.contentWidth - edgeSlack

    // Pages by the whole cards that fit, landing on a card boundary, so a
    // click never leaves half a card at either edge.
    function page(direction) {
        if (strip.count === 0)
            return
        const step = cardWidth + gap
        if (step <= 0)
            return
        const perPage = Math.max(1, Math.floor((strip.width + gap) / step + 1e-6))
        const target = (Math.round((strip.contentX - strip.originX) / step) + direction * perPage) * step
        glide.to = strip.originX + Math.max(0, Math.min(target, strip.contentWidth - strip.width))
        glide.restart()
    }

    implicitHeight: head.height + 12 + cardHeight + 4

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
    Item {
        y: head.height + 12 - 4
        width: parent.width
        height: root.cardHeight + 8
        clip: true

        ListView {
            id: strip

            y: 4
            width: parent.width
            height: parent.height - 4
            orientation: ListView.Horizontal
            spacing: root.gap
            boundsBehavior: Flickable.StopAtBounds
            // The chevrons move it; see the top of this file.
            interactive: false
            // A page's worth either side, so paging lands on cards that
            // already exist.
            cacheBuffer: Math.max(0, width)
            // Cards are buttons the user tabs and clicks through; the list
            // keeps no current item of its own to scroll towards.
            currentIndex: -1
            highlightFollowsCurrentItem: false
            keyNavigationEnabled: false

            NumberAnimation {
                id: glide

                target: strip
                property: "contentX"
                duration: 320
                easing.type: Easing.OutCubic
            }
        }
    }
}
