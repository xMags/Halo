import QtQuick
import Halo.App
import Halo.Ui

// The sign-in page: a frosted card over a fan of posters on the halo ring,
// with real backdrops crossfading behind. Dark in both themes, like the
// player: the art is the point, and the card's glass is drawn for a dark
// ground. The server is built in, so the page opens by asking that server how
// it signs people in and offers exactly that way, beside a form for a server
// of the person's own.
Item {
    id: root

    required property SignInController controller
    required property AppSession session
    required property AppWindow windowFrame
    required property bool titleBarShown

    // Dark whatever the theme.
    HaloTheme.scheme: HaloTheme.Dark

    // Only while the page shows: signed in, the page is hidden but kept, and
    // its pictures, layers and crossfade timer would stay with it.
    Loader {
        anchors.fill: parent
        active: root.visible
        sourceComponent: SignInBackdrop {}
    }

    // The stage measures itself: a window too narrow for the fan keeps the
    // card alone and centred, and one too short scrolls rather than clipping it.
    SmoothWheel {
        flickable: stage
    }

    Flickable {
        id: stage

        readonly property bool fanShown: width >= 1100

        anchors.fill: parent
        anchors.topMargin: root.titleBarShown ? HaloTheme.titleBarHeight : 0
        contentWidth: width
        contentHeight: Math.max(height, deck.height)
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        // The deck spans the card and the fan's full reach, so centring it
        // centres the whole composition; the card sits on its vertical middle.
        Item {
            id: deck

            width: stage.fanShown ? 1060 : card.width
            height: Math.max(600, card.height + 48)
            x: Math.max(0, (stage.width - width) / 2)
            y: Math.max(0, (stage.height - height) / 2)

            PosterFan {
                anchors.fill: parent
                visible: stage.fanShown
            }

            SignInCard {
                id: card

                controller: root.controller
                session: root.session
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(460, stage.width - 48)
                z: 6
            }
        }
    }

    TitleBar {
        width: parent.width
        visible: root.titleBarShown
        windowFrame: root.windowFrame
    }
}
