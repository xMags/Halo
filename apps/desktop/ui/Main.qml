pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Window
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The interface window: frameless and see-through, kept exactly over the
// window mpv paints. Whatever is not drawn here shows the video beneath.
Window {
    id: root

    required property MpvPlayer player
    required property AppWindow windowFrame
    required property ThemeContext theme
    required property Navigator navigator
    required property AppSession session
    required property SignInController signIn
    required property HomeModel home
    required property DetailModel detail
    required property SourcesModel sources
    required property SourcesModel availability
    required property CatalogPager catalogPager
    required property PlaybackSession playback
    required property PlayerTracks tracks
    required property PlayerChapters chapters
    required property DownloadsModel downloads
    required property DownloadAttention downloadAttention
    required property LibraryModel library
    required property HistoryModel history
    required property SearchModel search
    required property PersonModel person
    required property AppVolume appVolume
    required property ScrubPreview scrubPreview
    required property HeroLogoJudge heroLogo
    required property HeroLogoJudge homeHeroLogo
    required property NextEpisode nextEpisode
    required property SettingsModel settingsModel
    required property TmdbKeyModel tmdbKeyModel
    required property AccountPicture accountPicture
    required property Updates updates
    required property OldAppNotice oldApp

    // Takes a title off Continue watching by forgetting every video of it in
    // the history. One video goes at once; more asks first, since it also
    // forgets where each of them stopped.
    function removeFromContinue(itemId, name) {
        const count = history.titleCount(itemId)
        if (count === 0)
            return
        if (count === 1) {
            history.removeTitle(itemId)
            return
        }
        dialogs.show({
            title: qsTr("Remove %1 from Continue watching?").arg(name),
            body: qsTr("This forgets all %1 videos of it in your history: where you stopped and what you watched. Playing it again starts over.").arg(count),
            primary: qsTr("Remove"),
            close: qsTr("Cancel"),
            destructive: true
        }, confirmed => {
            if (confirmed)
                history.removeTitle(itemId)
        })
    }
    /// Shows the player alone, over a file given on the command line, instead
    /// of the app (`--player`, for video checks).
    property bool playerMode: false
    /// Shows the control gallery, inside the shell, instead of the app.
    property bool gallery: false
    /// A check run's `--check <action>`: a state shown for a picture that no
    /// other check run reaches. Empty in a normal run.
    property string checkAction: ""

    /// Set once the first page is in place. The application keeps both
    /// windows hidden until then, so the window never appears empty.
    property bool pageReady: false

    readonly property bool titleBarShown: windowFrame.drawsTitleBar && !windowFrame.fullscreen
    readonly property int titleBarHeight: HaloTheme.titleBarHeight

    // On the window, so popups, which inherit from their window and not from
    // the item that owns them, are themed too.
    HaloTheme.context: root.theme

    // Shown and placed by the app window (AppWindow), never by itself.
    visible: false
    // Opaque under the pages, black behind video. Where the app draws the
    // frame the window is clear, for the rounded corners, and the scene
    // paints this ground itself (`hdrScene`).
    readonly property color ground: root.videoShown ? "black" : HaloTheme.palette.window
    color: windowFrame.drawsFrame ? "transparent" : ground
    title: "Halo"

    // The outline Windows 11 draws around the window, in the theme's colour:
    // left to the system, it is drawn black while the window is resized.
    Binding {
        target: root.windowFrame
        property: "borderColor"
        // Read through the window: a Binding has no theme context of its own.
        value: root.HaloTheme.palette.windowBorder
    }

    Component.onCompleted: {
        pageReady = true
        if (Qt.platform.os !== "windows")
            return
        // Popups draw in the window's overlay; inside the scene they reach
        // the screen through the HDR compositor like everything else.
        T.Overlay.overlay.parent = hdrScene
    }

    // Playing: the video shows through this page, with its controls over it.
    readonly property bool playing: !playerMode && !gallery && session.showApp
                                    && navigator.screen.name === "player"

    // Leaving the player leaves fullscreen: the pages are not made for it.
    onPlayingChanged: {
        if (!playing && windowFrame.fullscreen)
            windowFrame.fullscreen = false
    }

    // Puts text on the clipboard through a hidden field, the one way plain QML can.
    function copyToClipboard(text) {
        clipboardField.text = text
        clipboardField.selectAll()
        clipboardField.copy()
    }

    TextEdit {
        id: clipboardField

        visible: false
    }

    // A "Ready to watch" notification was clicked: its Play button plays the
    // saved video, the notification itself opens Downloads.
    Connections {
        target: root.downloadAttention

        function onPlayRequested(jobId) {
            const file = root.downloads.fileOf(jobId)
            if (file.length === 0) {
                root.navigator.setRoot("downloads")
                return
            }
            root.playback.start(root.downloads.subjectOf(jobId),
                                { url: file, subtitle: root.downloads.subtitleOf(jobId) })
            if (root.navigator.screen.name !== "player")
                root.navigator.push({ name: "player" })
        }

        function onDownloadsRequested() {
            root.navigator.setRoot("downloads")
        }
    }

    // Saves a source's video on this device. Another saved source of the
    // same video is replaced only when the person says so.
    function saveSource(source, subject, replace) {
        const answer = downloads.save(subject, source, replace)
        if (answer === "") {
            navigator.closeSheet()
            navigator.setRoot("downloads")
            return
        }
        if (answer === "exists") {
            navigator.closeSheet()
            navigator.setRoot("downloads")
        } else if (answer === "replace") {
            dialogs.show({
                title: qsTr("Replace the saved copy?"),
                body: qsTr("This video is already saved from another source. Downloading this one deletes the saved copy."),
                primary: qsTr("Replace"),
                close: qsTr("Cancel"),
                destructive: true
            }, confirmed => {
                if (confirmed)
                    root.saveSource(source, subject, true)
            })
        } else {
            dialogs.show({ title: qsTr("Could not download"), body: answer, primary: qsTr("OK") }, () => {})
        }
    }

    function closePlayer() {
        playback.stop()
        navigator.pop()
    }

    // Back to this video's sources sheet, over the screen it was opened from.
    function chooseAnotherSource() {
        // A copy: stopping clears the session's own.
        const subject = Object.assign({}, playback.subject)
        closePlayer()
        if ((subject.videoId || "").length > 0)
            navigator.openSheet(subject)
    }

    // The picture. Always in the scene, so mpv has its render context before
    // any file loads; it takes no room while nothing plays.
    readonly property bool videoShown: (root.playerMode || root.playing) && !root.gallery

    // While the window may show HDR10, the whole scene reaches the screen
    // through the HDR compositor below (until the first frame says the
    // window is SDR): everything is drawn into one layer, popups included,
    // and the compositor blends it with the video in linear light and
    // encodes it for the display. Windows only; elsewhere the output is SDR.
    readonly property bool hdrComposite: Qt.platform.os === "windows"
                                         && (!videoSurface.outputKnown || videoSurface.hdr)

    Component {
        id: hdrCompositor

        ShaderEffect {
            readonly property real windowWidth: Math.max(1, root.width)
            readonly property real windowHeight: Math.max(1, root.height)
            property var video: videoSurface
            property real sdrWhite: videoSurface.sdrWhiteNits
            property real hdr: videoSurface.hdr ? 1 : 0
            property vector4d videoRect: Qt.vector4d(videoSurface.x / windowWidth, videoSurface.y / windowHeight,
                                                     videoSurface.width / windowWidth,
                                                     videoSurface.height / windowHeight)

            fragmentShader: "qrc:/qt/qml/Halo/Ui/shaders/hdr_compositor.frag.qsb"
        }
    }

    // The frame the app draws where the system draws none (Linux): rounded
    // corners, outline and resize borders while the window floats. Above
    // every popup (Qt's overlay stands at z 1000001), so none reaches past it.
    readonly property bool framed: windowFrame.drawsFrame && !windowFrame.maximized && !windowFrame.fullscreen

    WindowCorners {
        anchors.fill: parent
        z: 2000000
        visible: root.framed
    }

    ResizeBorders {
        anchors.fill: parent
        z: 2000000
        visible: root.framed
        windowFrame: root.windowFrame
    }

    // The Downloads page, for the check action that asks it.
    property DownloadsPage checkDownloads: null
    property HistoryPage checkHistory: null

    // Everything the window shows, in one item: while `hdrComposite` holds it
    // is drawn into a layer that the HDR compositor turns into the picture.
    // (Not the window's content item: a layer's effect is drawn by the
    // layered item's parent, which the content item does not have.)
    Item {
        id: hdrScene

        // Qt keeps the window in whole logical pixels, so at a fractional
        // scale the scene is drawn stretched by up to half a pixel to fill the
        // real client area (`physicalSize`). Unnoticed on lines and text,
        // which land on pixels anyway, it puts every picture a growing
        // fraction of a pixel off towards the right and bottom, and pictures
        // drawn between pixels read as blur. Sized to the real area and
        // scaled back, the scene maps at exactly the screen's ratio again.
        readonly property real pixelRatio: PixelAlign.grid.ratio
        readonly property size physical: root.windowFrame ? root.windowFrame.physicalSize : Qt.size(0, 0)
        readonly property bool corrected: physical.width > 0 && physical.height > 0

        width: corrected ? physical.width / pixelRatio : parent.width
        height: corrected ? physical.height / pixelRatio : parent.height
        transform: Scale {
            xScale: hdrScene.corrected ? root.width * hdrScene.pixelRatio / hdrScene.physical.width : 1
            yScale: hdrScene.corrected ? root.height * hdrScene.pixelRatio / hdrScene.physical.height : 1
        }
        layer.enabled: root.hdrComposite
        layer.effect: hdrCompositor

        // The window's ground, where the window itself is clear.
        Rectangle {
            anchors.fill: parent
            visible: root.windowFrame.drawsFrame
            color: root.ground
        }

        Rectangle {
            anchors.fill: parent
            // Under the compositor the video's surroundings are black already.
            visible: root.videoShown && !root.hdrComposite
            color: "black"
        }

        VideoSurface {
            id: videoSurface

            objectName: "videoSurface"
            // Drawn by the HDR compositor instead, while it runs.
            opacity: root.hdrComposite ? 0 : 1

            // Clear of the title bar while windowed.
            readonly property real clearance: root.windowFrame.drawsTitleBar && !root.windowFrame.fullscreen
                                        ? root.titleBarHeight : 0

            x: 0
            y: clearance
            width: root.videoShown ? parent.width : 0
            height: root.videoShown ? parent.height - clearance : 0
            player: root.player
        }

        // The video player: opened with `--player` for a file alone, or by
        // choosing a source once signed in.
        Item {
            anchors.fill: parent
            visible: (root.playerMode || root.playing) && !root.gallery
            enabled: visible
            // Dark in both themes, as the player is.
            HaloTheme.scheme: HaloTheme.Dark

            PlayerControls {
                id: playerControls

                objectName: "playerControls"
                anchors.fill: parent
                // The HDR compositor draws the video itself, where the glass
                // cannot copy it: there the controls keep their plain fills.
                video: root.hdrComposite ? null : videoSurface
                visible: root.playing || root.playerMode
                pinned: root.checkAction === "controls" || root.checkAction.startsWith("player-")
                // `player-audio`, `player-subtitles`, `player-appearance`,
                // `player-chapters` and `player-speed` open that menu (the Subtitles menu's style
                // page for `player-appearance`); `player-keys` the keys' card.
                menu: {
                    switch (root.checkAction) {
                    case "player-audio":
                        return "audio"
                    case "player-subtitles":
                    case "player-appearance":
                        return "subtitles"
                    case "player-speed":
                        return "speed"
                    case "player-chapters":
                        return "chapters"
                    }
                    return ""
                }
                subtitlePage: root.checkAction === "player-appearance" ? "style" : "tracks"
                shortcutsOpen: root.checkAction === "player-keys"
                canGoBack: !root.playerMode
                onBackRequested: root.closePlayer()
                notReady: root.playing ? root.playback.notReady : ({})
                refusal: root.playing ? root.playback.refusal : ({})
                backLabel: root.navigator.below === "detail" ? qsTr("Back to title") : qsTr("Back")
                onTakeOverRequested: screenId => root.playback.takeOver(screenId)
                canChooseSource: !root.playerMode && (root.playback.subject.videoId || "").length > 0
                onRetryRequested: root.playback.retry()
                onChooseSourceRequested: root.chooseAnotherSource()
                topInset: root.titleBarShown ? root.titleBarHeight : 0
                // The show leads; an episode's own name goes beneath it.
                heading: root.playback.showName.length > 0 ? root.playback.showName : root.playback.title
                episodeTag: root.playback.subtitle
                episodeName: root.playback.showName.length > 0 && root.playback.title !== root.playback.showName
                             ? root.playback.title : ""
                settings: root.settingsModel
                nextEpisode: root.nextEpisode
                player: root.player
                tracks: root.tracks
                chapters: root.chapters
                appVolume: root.appVolume
                scrubPreview: root.scrubPreview
                windowFrame: root.windowFrame
            }

            // The next episode has no source to play by itself: its sources
            // sheet opens in place of the player.
            Connections {
                target: root.nextEpisode

                function onSourcesNeeded(subject: var) {
                    root.closePlayer()
                    root.navigator.openSheet(subject)
                }
            }

            Shortcut {
                sequence: "Backspace"
                enabled: root.playing
                onActivated: root.closePlayer()
            }

            // Escape peels one layer: fullscreen first (the player's own shortcut),
            // then the player itself.
            Shortcut {
                sequence: "Escape"
                enabled: root.playing && !root.windowFrame.fullscreen && !playerControls.menuOpen && !playerControls.shortcutsOpen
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
            id: signInPage

            anchors.fill: parent
            visible: !root.playerMode && !root.gallery && !root.session.showApp
            controller: root.signIn
            session: root.session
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
                updates: root.updates
                windowFrame: root.windowFrame
                titleBarShown: root.titleBarShown
                nav.activeTransfers: root.downloads.active
                nav.accountName: root.session.accountName
                nav.accountRole: root.session.accountLabel
                nav.accountPicture: root.accountPicture.url.toString()

                HomePage {
                    anchors.fill: parent
                    visible: root.navigator.section === "home" && root.navigator.screen.name !== "detail" && root.navigator.screen.name !== "catalog" && root.navigator.screen.name !== "person"
                    model: root.home
                    search: root.search
                    library: root.library
                    navigator: root.navigator
                    breakpoints: appShell.breakpoints
                    heroLogo: root.homeHeroLogo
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
                    availability: root.availability
                    downloads: root.downloads
                    heroLogo: root.heroLogo
                    navigator: root.navigator
                    contextMenu: contextMenu
                    breakpoints: appShell.breakpoints

                    // Back to the visit the title was opened for (from the
                    // player, a person, another page) keeps what is loaded
                    // and where the page was scrolled to.
                    Connections {
                        target: root.navigator
                        function onScreenChanged() {
                            const screen = root.navigator.screen
                            if (screen.name !== "detail" || root.navigator.entry === detailPage.openedEntry)
                                return
                            detailPage.openedEntry = root.navigator.entry
                            root.detail.open(screen.type, screen.id)
                            // A visit come back to after another title shows
                            // the season it was left on.
                            const season = root.navigator.kept("season")
                            if (season !== undefined)
                                root.detail.showSeason(season)
                        }
                    }
                }

                SourcesSheet {
                    anchors.fill: parent
                    z: 5
                    model: root.sources
                    navigator: root.navigator
                    onSaveRequested: (source, subject) => root.saveSource(source, subject, false)
                    downloads: root.downloads
                    onCopyRequested: text => root.copyToClipboard(text)
                    onPlaySavedRequested: jobId => {
                        root.playback.start(root.downloads.subjectOf(jobId),
                                            { url: root.downloads.fileOf(jobId), subtitle: root.downloads.subtitleOf(jobId) })
                        root.navigator.closeSheet()
                        root.navigator.push({ name: "player" })
                    }
                    onSourceChosen: (source, subject) => {
                        root.playback.start(subject, source)
                        root.navigator.closeSheet()
                        root.navigator.push({ name: "player" })
                    }
                }

                DownloadsPage {
                    id: downloadsPage

                    Component.onCompleted: root.checkDownloads = downloadsPage
                    anchors.fill: parent
                    visible: root.navigator.section === "downloads" && root.navigator.screen.name === "downloads"
                    model: root.downloads
                    playback: root.playback
                    navigator: root.navigator
                    dialogs: dialogs
                    contextMenu: contextMenu
                    settings: root.settingsModel
                    breakpoints: appShell.breakpoints
                }

                SearchPage {
                    id: searchPage

                    anchors.fill: parent
                    visible: root.navigator.section === "search" && root.navigator.screen.name === "search"
                    model: root.search
                    session: root.session
                    navigator: root.navigator
                    breakpoints: appShell.breakpoints

                    Connections {
                        target: root.search

                        function onOpenTitle(type, id) {
                            root.navigator.push({ name: "detail", type: type, id: id })
                        }

                        function onPlayLink(url, title) {
                            root.playback.start({ type: "movie", title: title, videoId: "", itemId: "" }, { url: url })
                            root.navigator.push({ name: "player" })
                        }
                    }

                    // Ctrl+K from any browse page lands here with the box
                    // focused; never from behind an open dialog.
                    Shortcut {
                        sequence: "Ctrl+K"
                        enabled: root.session.showApp && !root.playing && !dialogs.active
                        onActivated: {
                            root.navigator.setRoot("search")
                            searchPage.focusBox()
                        }
                    }
                }

                AddonsPage {
                    anchors.fill: parent
                    visible: root.navigator.section === "addons" && root.navigator.screen.name === "addons"
                    model: root.settingsModel
                    navigator: root.navigator
                    breakpoints: appShell.breakpoints
                    actions: addonActions
                    addDialog: addAddonDialog
                }

                AddonPage {
                    anchors.fill: parent
                    visible: root.navigator.section === "addons" && root.navigator.screen.name === "addon"
                    model: root.settingsModel
                    navigator: root.navigator
                    breakpoints: appShell.breakpoints
                    actions: addonActions
                }

                SettingsPage {
                    anchors.fill: parent
                    visible: root.navigator.section === "settings" && root.navigator.screen.name === "settings"
                    model: root.settingsModel
                    session: root.session
                    tmdbKey: root.tmdbKeyModel
                    accountPicture: root.accountPicture.url.toString()
                    theme: root.theme
                    navigator: root.navigator
                    breakpoints: appShell.breakpoints
                    dialogs: dialogs
                    updates: root.updates
                    oldApp: root.oldApp
                    onVisibleChanged: if (visible) root.oldApp.refresh()
                }

                PersonPage {
                    anchors.fill: parent
                    visible: root.navigator.screen.name === "person"
                    model: root.person
                    navigator: root.navigator
                    breakpoints: appShell.breakpoints
                }

                LibraryPage {
                    anchors.fill: parent
                    visible: root.navigator.section === "library" && root.navigator.screen.name === "library"
                    model: root.library
                    navigator: root.navigator
                    breakpoints: appShell.breakpoints
                    onVisibleChanged: if (visible) root.library.refresh()
                }

                HistoryPage {
                    id: historyPage

                    Component.onCompleted: root.checkHistory = historyPage
                    anchors.fill: parent
                    visible: root.navigator.section === "history" && root.navigator.screen.name === "history"
                    model: root.history
                    navigator: root.navigator
                    breakpoints: appShell.breakpoints
                    dialogs: dialogs
                    library: root.library
                    contextMenu: contextMenu
                    onVisibleChanged: if (visible) root.history.refresh()
                }

                SignedInNote {
                    anchors.fill: parent
                    visible: root.navigator.section !== "home" && root.navigator.section !== "downloads" && root.navigator.section !== "library" && root.navigator.section !== "search" && root.navigator.section !== "settings" && root.navigator.section !== "addons" && root.navigator.section !== "history" && root.navigator.screen.name !== "detail" && root.navigator.screen.name !== "catalog" && root.navigator.screen.name !== "person"
                    session: root.session
                }
            }
        }

        Loader {
            objectName: "shellLoader"
            anchors.fill: parent
            active: root.gallery
            sourceComponent: Shell {
                id: galleryShell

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

        // The retired Halo app, still installed for all users: asked once,
        // a moment after the app opens; Settings offers it after that.
        Timer {
            interval: 1500
            running: !root.playerMode && !root.gallery && root.pageReady && root.oldApp.shouldAsk
            onTriggered: {
                root.oldApp.markAsked()
                dialogs.show({
                    title: qsTr("Remove the old Halo?"),
                    body: qsTr("Halo %1 is still installed from before. This version replaces it. Removing it also deletes the videos it downloaded and its settings. Windows asks for permission first.").arg(root.oldApp.version),
                    primary: qsTr("Uninstall"),
                    close: qsTr("Not now"),
                    destructive: true
                }, confirmed => {
                    if (confirmed)
                        root.oldApp.uninstall()
                })
            }
        }

        // Something the session needs the person to read once, such as
        // add-ons of this PC that could not move into the account.
        Connections {
            target: root.session

            function onNotice(title, body) {
                dialogs.show({ title: title, body: body, primary: qsTr("OK") }, () => {})
            }
        }

        Connections {
            target: root.navigator

            // A poster's menu: open it, and keep it in the library or not.
            // A Continue watching card can also leave that shelf.
            function onTitleMenuRequested(meta, x, y, keyboard) {
                const saved = root.library.contains(meta)
                const continueItem = meta.continueItemId || ""
                const leaveContinue = continueItem.length === 0 ? [] : [
                    { separator: true },
                    {
                        label: qsTr("Remove from Continue watching"),
                        icon: "delete",
                        danger: true,
                        action: () => root.removeFromContinue(continueItem, meta.name || "")
                    }
                ]
                contextMenu.openAt(x, y, [
                    {
                        label: qsTr("Open details"),
                        icon: "info",
                        action: () => root.navigator.push({ name: "detail", type: meta.type, id: meta.id })
                    },
                    { separator: true },
                    saved
                        ? { label: qsTr("Remove from library"), icon: "unfavorite", danger: true, action: () => root.library.toggle(meta) }
                        : { label: qsTr("Add to library"), icon: "star", action: () => root.library.toggle(meta) }
                ].concat(leaveContinue), keyboard)
            }
        }

        // `--check soak`: tours the pages over and over, for watching memory.
        Timer {
            id: soak

            readonly property var steps: [
                { root: "home" },
                { title: { type: "movie", id: "tt0133093" } },
                { title: { type: "movie", id: "tt1375666" } },
                { title: { type: "series", id: "tt0903747" } },
                { root: "library" },
                { title: { type: "movie", id: "tt0111161" } },
                { title: { type: "series", id: "tt0944947" } },
                { root: "history" },
                { root: "search" },
                { title: { type: "movie", id: "tt0468569" } },
                { root: "downloads" },
                { root: "addons" },
                { root: "settings" }
            ]
            property int step: 0

            interval: 1200
            repeat: true
            running: root.checkAction === "soak" && root.session.showApp
            onTriggered: {
                const next = steps[step % steps.length]
                step += 1
                if (next.root !== undefined) {
                    root.navigator.setRoot(next.root)
                    return
                }
                root.navigator.setRoot("home")
                root.navigator.push({ name: "detail", type: next.title.type, id: next.title.id })
            }
        }

        // `--check browse-soak`: browses as a person does, with new pictures
        // every step: searches a word, opens its first three results, then
        // the next word. For memory runs against real add-ons.
        Timer {
            readonly property var words: ["star", "love", "war", "night", "king", "dark", "city", "last",
                "blue", "house", "game", "world", "time", "road", "fire", "ghost", "river", "moon",
                "storm", "secret", "black", "summer", "dragon", "island", "queen", "wolf", "glass",
                "silver", "winter", "garden"]
            property int word: 0
            property int opened: 0

            interval: 2500
            repeat: true
            running: root.checkAction === "browse-soak" && root.session.showApp
            onTriggered: {
                if (opened === 0) {
                    root.navigator.setRoot("search")
                    root.search.submit(words[word % words.length])
                    word += 1
                    opened = 1
                    return
                }
                const found = root.search.results
                if (opened <= 3 && opened <= found.length) {
                    const pick = found[opened - 1]
                    root.navigator.setRoot("search")
                    root.navigator.push({ name: "detail", type: pick.type, id: pick.id })
                    opened += 1
                    return
                }
                opened = 0
            }
        }

        // `--check scroll` (or `scroll-<pixels>`): once the page has loaded,
        // scrolls every visible scrolling view down by 300 (or the pixels
        // given), or to its end.
        Timer {
            interval: 7000
            running: root.checkAction.startsWith("scroll") && root.session.showApp
            onTriggered: {
                const amount = parseInt(root.checkAction.split("-")[1] || "300")
                const scrollDown = item => {
                    if (!item.visible)
                        return
                    if (item.contentHeight !== undefined && item.contentY !== undefined
                            && item.topMargin !== undefined) {
                        const end = item.originY + item.contentHeight + item.bottomMargin - item.height
                        item.contentY = Math.max(item.contentY, Math.min(item.contentY + amount, end))
                    }
                    for (const child of item.children)
                        scrollDown(child)
                }
                scrollDown(root.contentItem)
            }
        }

        // The own-server sign-in form, from a signed-out check profile.
        Timer {
            interval: 2500
            running: root.checkAction.startsWith("own-server") && !root.session.showApp
            onTriggered: {
                root.signIn.openCustom()
                if (root.checkAction !== "own-server-password")
                    return
                const findTabs = item => {
                    if (item.objectName === "customMethod")
                        return item
                    for (const child of item.children) {
                        const found = findTabs(child)
                        if (found)
                            return found
                    }
                    return null
                }
                const tabs = findTabs(signInPage)
                if (tabs)
                    tabs.activated(1)
            }
        }

        // Runs the check action once the first page has settled.
        Timer {
            interval: 2500
            running: root.checkAction.length > 0 && root.session.showApp
            onTriggered: {
                switch (root.checkAction) {
                case "delete-all":
                    root.navigator.setRoot("downloads")
                    Qt.callLater(() => root.checkDownloads.deleteAll())
                    break
                case "title-menu":
                    root.navigator.showTitleMenu({ type: "movie", id: "tt0133093", name: "The Matrix" }, 420, 320, false)
                    break
                case "continue-menu":
                    root.navigator.showTitleMenu({ type: "series", id: "tt0903747", name: "Breaking Bad", continueItemId: "series:tt0903747" }, 420, 320, false)
                    break
                case "history-menu":
                    root.navigator.setRoot("history")
                    Qt.callLater(() => {
                        const entry = root.history.groups[0].entries[0]
                        root.checkHistory.showMenu(entry, 640, 300, false)
                    })
                    break
                case "continue-remove":
                    root.removeFromContinue("series:tt0903747", "Breaking Bad")
                    break
                case "sheet-filter-hd":
                    root.sources.filter = 3
                    break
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

        // Over everything the confirmation dialogs cover, under any one of
        // them raised while it is open.
        AddAddonDialog {
            id: addAddonDialog

            anchors.fill: parent
            anchors.topMargin: root.titleBarShown ? root.titleBarHeight : 0
            z: 49
            model: root.settingsModel
        }

        AddonActions {
            id: addonActions

            model: root.settingsModel
            dialogs: dialogs
            quiet: addAddonDialog.visible
        }
    }
}
