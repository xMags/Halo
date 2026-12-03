pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// The interface window: frameless and see-through, kept exactly over the
// window mpv paints. Whatever is not drawn here shows the video beneath.
Window {
    id: root

    required property MpvPlayer player
    required property WindowPair windowFrame
    required property ThemeContext theme
    required property Navigator navigator
    required property AppSession session
    required property SignInController signIn
    required property HomeModel home
    required property DetailModel detail
    required property SourcesModel sources
    required property CatalogPager catalogPager
    required property PlaybackSession playback
    required property PlayerTracks tracks
    /// Shows the Stage 0 video prototype instead of the app.
    property bool playerMode: false
    /// Shows the control gallery, inside the shell, instead of the app.
    property bool gallery: false

    /// Set once the first page is in place. The application keeps both
    /// windows hidden until then, so the window never appears empty.
    property bool pageReady: false

    readonly property bool titleBarShown: windowFrame.drawsTitleBar && !windowFrame.fullscreen
    readonly property int titleBarHeight: HaloTheme.titleBarHeight

    // On the window, so popups, which inherit from their window and not from
    // the item that owns them, are themed too.
    HaloTheme.context: root.theme

    // Shown and placed by the window pair, never by itself.
    visible: false
    color: "transparent"
    title: "Halo Preview"

    Component.onCompleted: pageReady = true

    // Playing: the video shows through this page, with its controls over it.
    readonly property bool playing: !playerMode && !gallery && session.showApp
                                    && navigator.screen.name === "player"

    function closePlayer() {
        playback.stop()
        navigator.pop()
    }

    // The video player: opened with `--player` for the bare prototype, or by
    // choosing a source once signed in.
    Item {
        anchors.fill: parent
        visible: (root.playerMode || root.playing) && !root.gallery
        enabled: visible
        // Dark in both themes, as the player is.
        HaloTheme.scheme: HaloTheme.Dark

        PlayerControls {
            anchors.fill: parent
            visible: root.playing
            player: root.player
            tracks: root.tracks
            windowFrame: root.windowFrame
        }

        PrototypePlayer {
            anchors.fill: parent
            visible: root.playerMode
            player: root.player
            windowFrame: root.windowFrame
            titleBarShown: root.titleBarShown
        }

        // The way back, and what is playing.
        Row {
            visible: root.playing
            x: 16
            y: root.titleBarHeight + 14
            spacing: 12
            opacity: 0.92

            IconButton {
                controlSize: 36
                iconName: "back"
                Accessible.name: qsTr("Back")
                onClicked: root.closePlayer()
            }

            Label {
                anchors.verticalCenter: parent.verticalCenter
                text: [root.playback.title, root.playback.subtitle].filter(t => t.length > 0).join("  ·  ")
                font.pixelSize: 16
                font.weight: Font.DemiBold
                color: "#ffffff"
            }
        }

        Shortcut {
            sequence: "Backspace"
            enabled: root.playing
            onActivated: root.closePlayer()
        }

        // Opaque: mpv keeps the picture clear of the bar with its top margin.
        Rectangle {
            width: parent.width
            height: root.titleBarHeight
            visible: root.titleBarShown
            color: HaloTheme.palette.window

            TitleBar {
                anchors.fill: parent
                windowFrame: root.windowFrame
            }
        }
    }

    // The sign-in page, until there is an account to show the app to.
    SignInPage {
        anchors.fill: parent
        visible: !root.playerMode && !root.gallery && !root.session.showApp
        controller: root.signIn
        windowFrame: root.windowFrame
        titleBarShown: root.titleBarShown
    }

    // The signed-in app. Its pages come with the stages that build them; for
    // now it is the shell around a note saying who is signed in.
    Loader {
        anchors.fill: parent
        active: !root.playerMode && !root.gallery && root.session.showApp
        visible: !root.playing
        sourceComponent: Shell {
            id: appShell

            navigator: root.navigator
            windowFrame: root.windowFrame
            titleBarShown: root.titleBarShown
            nav.accountName: root.session.accountName
            nav.accountRole: root.session.accountLabel

            HomePage {
                anchors.fill: parent
                visible: root.navigator.section === "home" && root.navigator.screen.name !== "detail" && root.navigator.screen.name !== "catalog"
                model: root.home
                navigator: root.navigator
                breakpoints: appShell.breakpoints
            }

            CatalogPage {
                anchors.fill: parent
                visible: root.navigator.screen.name === "catalog"
                pager: root.catalogPager
                navigator: root.navigator
                breakpoints: appShell.breakpoints
            }

            DetailPage {
                id: detailPage

                anchors.fill: parent
                visible: root.navigator.screen.name === "detail"
                model: root.detail
                navigator: root.navigator
                breakpoints: appShell.breakpoints

                Connections {
                    target: root.navigator
                    function onScreenChanged() {
                        const screen = root.navigator.screen
                        if (screen.name === "detail")
                            root.detail.open(screen.type, screen.id)
                    }
                }
            }

            SourcesSheet {
                anchors.fill: parent
                z: 5
                model: root.sources
                navigator: root.navigator
                onSourceChosen: (source, subject) => {
                    root.playback.start(subject, source)
                    root.navigator.closeSheet()
                    root.navigator.push({ name: "player" })
                }
            }

            SignedInNote {
                anchors.fill: parent
                visible: root.navigator.section !== "home" && root.navigator.screen.name !== "detail" && root.navigator.screen.name !== "catalog"
                session: root.session
            }
        }
    }

    Loader {
        objectName: "shellLoader"
        anchors.fill: parent
        active: root.gallery
        sourceComponent: Shell {
            objectName: "shell"
            navigator: root.navigator
            windowFrame: root.windowFrame
            titleBarShown: root.titleBarShown

            Gallery {
                anchors.fill: parent
                navigator: root.navigator
                dialogs: dialogs
                contextMenu: contextMenu
            }
        }
    }

    ContextMenu {
        id: contextMenu

        objectName: "contextMenu"
    }

    // Under the title bar, so the window buttons work while a dialog is open.
    DialogHost {
        id: dialogs

        objectName: "dialogs"
        anchors.fill: parent
        anchors.topMargin: root.titleBarShown ? root.titleBarHeight : 0
        z: 50
    }
}
