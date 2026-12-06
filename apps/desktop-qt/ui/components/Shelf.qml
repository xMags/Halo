pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Window
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A horizontal shelf: a header, then a strip of cards that scrolls
// sideways. The chevrons keep their place in the header but show only
// while the pointer is on the shelf (or one of them has the focus); the one
// pointing at an end already in view is disabled. The page's own vertical
// scrolling is left alone.
//
// A whole number of cards fills the strip exactly, so none is ever cut at
// its edge: `minimumCardWidth` is the layout step's card width, and the
// cards stretch from it until one more would fit. The strip moves by its
// chevrons, a page of whole cards at a time, and by Shift with the wheel, a
// card a notch; either way it rests on a card boundary. A drag would leave
// half a card, so there is none.
//
// Cards come from `model` through `delegate`, all `cardWidth` wide. Only the
// cards in view (and a few beside them) exist: a catalog can hold a hundred
// titles, and every card alive holds its decoded poster and its layers.
// `action` items sit before the chevrons.
//
// Until it is `revealed`, the strip shows skeleton cards of the cards' own
// shape (`skeletonAspect`) instead: while its titles are `pending`, then
// until the cards in view report their art settled (`noteSettled`), or
// `revealWait` has passed. The real cards then replace the skeleton in one
// fade, so pictures never pop in one by one. `canReveal` holds the reveal
// back, so a page can reveal its shelves in order; `released` says the next
// one may go.
Item {
    id: root

    required property string title
    /// The quiet line beside the title, such as the owning add-on.
    property string source: ""
    property alias model: strip.model
    property alias delegate: strip.delegate
    /// The narrowest a card may be: the layout step's card width.
    required property real minimumCardWidth
    /// Every card's width: the strip's width shared by the whole cards that
    /// fit at `minimumCardWidth` or wider, cut down to whole device pixels so
    /// every card and its art start and end on the screen's pixels (Qt Quick
    /// does not snap them, and art drawn between pixels reads as blur).
    readonly property real cardWidth: {
        const minimum = minimumCardWidth
        const span = strip.width
        if (!(minimum > 0) || span < minimum)
            return minimum
        // The tolerance keeps a strip sized to hold exactly n cards from
        // reading as n - 1 through rounding in the division.
        const count = Math.max(1, Math.floor((span + gap) / (minimum + gap) + 1e-6))
        const ratio = (Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1)
        return Math.floor((span - (count - 1) * gap) / count * ratio) / ratio
    }
    /// Every card's height: the strip keeps it while the model is empty, so
    /// a shelf whose cards are released keeps its place on the page.
    required property real cardHeight
    /// How far the strip is scrolled, to keep while its cards are released.
    property alias contentX: strip.contentX
    property alias action: actionSlot.data

    /// The titles are not in yet: skeletons only.
    property bool pending: false
    /// The art's height over its width (1.5 for posters, 9/16 for stills),
    /// and its corner radius, for the skeleton cards.
    property real skeletonAspect: 1.5
    property real skeletonRadius: 10
    /// Whether this shelf may reveal yet (the one above it has).
    property bool canReveal: true
    /// The longest the cards wait for their art, in milliseconds.
    property int revealWait: 1500
    /// The real cards show; latched, so later loading never hides them again.
    property bool revealed: false
    /// The next shelf may reveal: this one has, or has held it back long
    /// enough (a slow add-on must not keep the rest of the page waiting).
    readonly property bool released: revealed || gateTimer.expired

    /// Whole cards in view, and how many of them must settle.
    readonly property int perPage: Math.max(1, Math.floor((strip.width + gap) / (cardWidth + gap) + 1e-6))
    readonly property int needed: Math.min(strip.count, perPage)
    // Indexes whose art has settled; `settledVersion` is passed to the count
    // so it is read again when one more settles.
    property var settledIndexes: ({})
    property int settledVersion: 0
    readonly property int settledInView: root.countSettled(needed, settledVersion)
    readonly property bool ready: !pending && (settledInView >= needed || waitTimer.expired)
    readonly property bool shouldReveal: !revealed && canReveal && ready

    /// How many of the first `count` cards have settled. `version` is what
    /// makes a binding over this follow `settledIndexes`.
    function countSettled(count: int, version: int): int {
        let settled = 0
        for (let i = 0; i < count; ++i) {
            if (root.settledIndexes[i] === true)
                ++settled
        }
        return settled
    }

    /// A card at `index` has its art in (or settled on its placeholder).
    function noteSettled(index) {
        if (settledIndexes[index] === true)
            return
        settledIndexes[index] = true
        ++settledVersion
    }

    onShouldRevealChanged: if (shouldReveal) revealDelay.restart()

    // A beat after the shelf above, so the page fills from the top down.
    Timer {
        id: revealDelay

        interval: 90
        onTriggered: root.revealed = true
    }

    Timer {
        id: waitTimer

        property bool expired: false

        interval: root.revealWait
        running: !root.pending && !root.revealed
        onTriggered: expired = true
    }

    Timer {
        id: gateTimer

        property bool expired: false

        interval: root.revealWait
        running: root.canReveal && !root.revealed
        onTriggered: expired = true
    }

    /// Gap between cards.
    readonly property real gap: 20
    /// Room around the strip's cards that is drawn but not laid out: a card
    /// grows into it under the pointer, its shadow spreads into it. Narrower
    /// than the gap, so no card beyond either end shows in it.
    readonly property real room: 12
    readonly property bool chevronsShown: shelfHover.hovered || previous.activeFocus || next.activeFocus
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

    // Wheel turn not yet worth a whole card (a touchpad sends small steps).
    property real wheelRest: 0

    /// Moves `cards` cards along (negative: back), from where the strip is
    /// headed if it is already moving, landing on a card boundary.
    function slide(cards) {
        if (strip.count === 0 || cards === 0)
            return
        const step = cardWidth + gap
        if (step <= 0)
            return
        const from = (glide.running ? glide.to : strip.contentX) - strip.originX
        const target = (Math.round(from / step) + cards) * step
        glide.to = strip.originX + Math.max(0, Math.min(target, strip.contentWidth - strip.width))
        glide.restart()
    }

    /// Scrolls the card that has the keyboard focus fully into view, so Tab
    /// never lands on a card cut off at either edge (and the cards past it
    /// get built, so Tab can go on to them).
    function revealFocused() {
        let card = root.Window.activeFocusItem
        // Only for the keyboard. A click focuses a card as well (the pointer
        // already chose what is in view, and a glide would fight a drag), and
        // so does a menu or sheet handing focus back as it closes, or the
        // window coming back to the front.
        const reason = (card as T.Control)?.focusReason
        if (reason !== Qt.TabFocusReason && reason !== Qt.BacktabFocusReason)
            return
        while (card && card.parent !== strip.contentItem)
            card = card.parent
        if (!card)
            return
        let target = glide.running ? glide.to : strip.contentX
        if (card.x < target)
            target = card.x
        else if (card.x + card.width > target + strip.width)
            target = card.x + card.width - strip.width
        else
            return
        glide.to = Math.max(strip.originX,
                            Math.min(target, strip.originX + strip.contentWidth - strip.width))
        glide.restart()
    }

    Connections {
        target: root.Window.window

        function onActiveFocusItemChanged() {
            root.revealFocused()
        }
    }

    implicitHeight: head.height + 14 + cardHeight + 4

    HoverHandler {
        id: shelfHover
    }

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

        AppText {
            id: sourceLabel

            anchors.left: titleLabel.right
            anchors.leftMargin: 10
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 3
            visible: root.source.length > 0
            text: root.source
            textFormat: Text.PlainText
            color: HaloTheme.palette.textTertiary
            font.family: HaloTheme.sansFamily
            font.pixelSize: 13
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
                id: previous

                controlSize: 28
                iconSize: 14
                iconName: "chevronLeft"
                quiet: true
                enabled: !root.atStart
                opacity: root.chevronsShown ? (enabled ? 1 : 0.4) : 0
                Accessible.name: qsTr("Scroll left")

                Behavior on opacity {
                    NumberAnimation {
                        duration: 160
                    }
                }
                onClicked: root.page(-1)
            }

            IconButton {
                id: next

                controlSize: 28
                iconSize: 14
                iconName: "chevronRight"
                quiet: true
                enabled: !root.atEnd
                opacity: root.chevronsShown ? (enabled ? 1 : 0.4) : 0
                Accessible.name: qsTr("Scroll right")

                Behavior on opacity {
                    NumberAnimation {
                        duration: 160
                    }
                }
                onClicked: root.page(1)
            }
        }
    }

    // The strip with `room` around it on every side: the band its cards
    // grow and cast their shadows into, pulled out so it does not change
    // the layout.
    Item {
        x: -root.room
        y: head.height + 14 - root.room
        width: parent.width + root.room * 2
        height: root.cardHeight + root.room * 2
        clip: true

        // Skeleton cards in the cards' own shape, until the shelf reveals.
        Row {
            x: root.room
            y: root.room
            spacing: root.gap
            visible: opacity > 0
            opacity: root.revealed ? 0 : 1

            Behavior on opacity {
                NumberAnimation {
                    duration: 260
                    easing.type: Easing.OutCubic
                }
            }

            Repeater {
                model: root.perPage

                Item {
                    readonly property real artHeight: Math.round(root.cardWidth * root.skeletonAspect)

                    width: root.cardWidth
                    height: root.cardHeight

                    Skeleton {
                        width: parent.width
                        height: parent.artHeight
                        radius: root.skeletonRadius
                    }

                    // Where the title and the line under it go.
                    Skeleton {
                        x: 1
                        y: parent.artHeight + 8 + 4
                        width: parent.width * 0.62
                        height: 12
                    }

                    Skeleton {
                        x: 1
                        y: parent.artHeight + 8 + 20 + 3 + 3
                        width: parent.width * 0.36
                        height: 10
                    }
                }
            }
        }

        // Shift with the wheel moves the strip a card a notch; the plain
        // wheel is left to the page.
        WheelHandler {
            target: null
            acceptedModifiers: Qt.ShiftModifier
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad

            onWheel: event => {
                // Windows sends it as a vertical turn with Shift held; some
                // devices send it sideways already.
                const turn = event.angleDelta.y !== 0 ? event.angleDelta.y : event.angleDelta.x
                if (turn === 0 || strip.count === 0) {
                    event.accepted = false
                    return
                }
                // A turn up (positive) moves back, as the page moves up.
                root.wheelRest -= turn
                const cards = root.wheelRest > 0 ? Math.floor(root.wheelRest / 120)
                                                 : Math.ceil(root.wheelRest / 120)
                root.wheelRest -= cards * 120
                root.slide(cards)
                event.accepted = true
            }
        }

        ListView {
            id: strip

            objectName: "shelfStrip"

            opacity: root.revealed ? 1 : 0
            // Hidden cards take no clicks.
            enabled: root.revealed
            Behavior on opacity {
                NumberAnimation {
                    duration: 260
                    easing.type: Easing.OutCubic
                }
            }

            x: root.room
            y: root.room
            width: parent.width - root.room * 2
            height: root.cardHeight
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
