pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The title page (`Detail.tsx`, detail.css): the title's art fills the top
// with the logo, facts and playback over it, and runs on behind the whole
// page blurred, so every panel below is frosted glass over the title's own
// colours. The page has its own palette in each theme (DetailPalette).
Item {
    id: root

    required property DetailModel model
    required property SourcesModel availability
    required property DownloadsModel downloads
    required property HeroLogoJudge heroLogo
    required property Navigator navigator
    required property ContextMenu contextMenu
    required property Breakpoints breakpoints

    // 32, then 48 from 1100 and 56 from 1500, by the content column.
    readonly property real gutter: width >= 1500 ? 56 : (width >= 1100 ? 48 : 32)
    // The hero: 74% of the page, 480 to 780.
    // Loading, or not yet asked: nothing to show but the skeleton, so an
    // empty hero (and the bar's play button) never flashes first.
    readonly property bool pending: model.loading
        || (model.error.length === 0 && Object.keys(model.title).length === 0)
    readonly property real heroHeight: Math.max(480, Math.min(780, height * 0.74))
    readonly property var title: model.title

    // The page can be reached before it exists (a title opened at start-up),
    // so it also looks at where the app already is.
    Component.onCompleted: {
        const screen = navigator.screen
        if (screen.name !== "detail")
            return
        openedEntry = navigator.entry
        model.open(screen.type, screen.id)
    }

    // A copy saved on this device plays whatever the account's plan says.
    // Read again whenever the downloads change.
    readonly property bool saved: downloads.count + downloads.active + (downloads.page ? 1 : 0) >= 0
                                  && downloads.saved(availability.subject.videoId || "")
    /// When the title can play again; empty when it can now.
    readonly property string waitLabel: availability.blocked && !saved ? availability.notice.label : ""

    /// The navigator's visit the title was opened for.
    property int openedEntry: -1

    // What the title is available as: asked once per video the page settles on.
    property string askedFor: ""
    // The title the entrance last played for.
    property string entered: ""

    Connections {
        target: root.model

        function onChanged() {
            const key = (root.title.type || "") + ":" + (root.title.id || "")
            if (root.title.id !== undefined && key !== root.entered && !root.model.loading) {
                root.entered = key
                scroller.contentY = 0
                hero.enter()
            }
            const subject = root.model.sheetSubject("")
            if (subject.videoId === undefined || subject.videoId.length === 0)
                return
            const asked = subject.type + ":" + subject.videoId
            if (asked === root.askedFor)
                return
            root.askedFor = asked
            root.availability.load(subject)
        }
    }

    // How the logo is drawn depends on the theme: judged again on either change.
    readonly property string logoUrl: title.logo || ""
    onLogoUrlChanged: judgeLogo()
    /// Whether the hero's main button has scrolled up under the top bar's
    /// room. The scroll and the hero's height, which move the button, are
    /// passed so a binding over this follows them.
    function playButtonPassed(contentY: real, heroHeight: real): bool {
        const button = hero.playButton
        return button.mapToItem(root, 0, button.height).y < 64
    }

    function judgeLogo() {
        heroLogo.judge(logoUrl, colors.light)
    }

    function openSheet(videoId) {
        navigator.openSheet(model.sheetSubject(videoId))
    }

    DetailPalette {
        id: colors

        // A QtObject cannot find the theme itself: it reads the page's.
        light: !root.HaloTheme.dark
        onLightChanged: root.judgeLogo()
    }

    // The pinned backdrop frosted once for the panels scrolling over it.
    FrostLayer {
        id: frost

        backdrop: backdrop
    }

    // Everything under the compact bar and the back button, which frost it.
    Item {
        id: stage

        anchors.fill: parent

        DetailBackdrop {
            id: backdrop

            anchors.fill: parent
            colors: colors
            source: root.title.background || ""
            artHeight: root.heroHeight
        }

        SmoothWheel {
            flickable: scroller
        }

        Flickable {
            id: scroller

            anchors.fill: parent
            contentWidth: width
            contentHeight: column.height
            boundsBehavior: Flickable.StopAtBounds
            T.ScrollBar.vertical: ScrollBar {}
            visible: !root.pending && root.model.error.length === 0

            Column {
                id: column

                width: scroller.width

                DetailHero {
                    id: hero

                    width: parent.width
                    height: root.heroHeight
                    colors: colors
                    model: root.model
                    availability: root.availability
                    waitLabel: root.waitLabel
                    gutter: root.gutter
                    logoTreatment: root.heroLogo.treatment
                    backdrop: backdrop
                    frost: frost
                    tracking: scroller.contentY
                    onOpenSources: root.openSheet("")
                }

                Column {
                    id: panels

                    x: root.gutter
                    width: parent.width - root.gutter * 2
                    spacing: 20
                    bottomPadding: 56

                    EpisodesPanel {
                        width: parent.width
                        height: implicitHeight
                        visible: root.title.isSeries === true
                        colors: colors
                        model: root.model
                        contextMenu: root.contextMenu
                        backdrop: backdrop
                        frost: frost
                        // Kept with this visit, so Back to it shows the same season.
                        onSeasonPicked: season => root.navigator.keep("season", season)
                        tracking: scroller.contentY
                        onOpenEpisode: videoId => root.openSheet(videoId)
                    }

                    // The cast and, beside it on a wide column, About.
                    Item {
                        id: split

                        readonly property bool hasCast: root.model.credits.length > 0
                        readonly property bool hasAbout: root.model.about.length > 0
                        readonly property bool sideBySide: hasCast && hasAbout && panels.width > 1040 - root.gutter * 2

                        width: parent.width
                        height: sideBySide ? cast.height
                                           : (hasCast ? cast.height : 0) + (hasCast && hasAbout ? 20 : 0)
                                             + (hasAbout ? about.height : 0)
                        visible: hasCast || hasAbout

                        CastPanel {
                            id: cast

                            width: split.sideBySide ? split.width - 360 - 20 : split.width
                            height: implicitHeight
                            visible: split.hasCast
                            colors: colors
                            model: root.model
                            navigator: root.navigator
                            backdrop: backdrop
                            frost: frost
                            tracking: scroller.contentY
                        }

                        AboutPanel {
                            id: about

                            x: split.sideBySide ? split.width - 360 : 0
                            y: split.sideBySide || !split.hasCast ? 0 : cast.height + 20
                            width: split.sideBySide ? 360 : split.width
                            height: split.sideBySide ? cast.height : implicitHeight
                            fixedHeight: split.sideBySide
                            visible: split.hasAbout
                            colors: colors
                            model: root.model
                            backdrop: backdrop
                            frost: frost
                            tracking: scroller.contentY
                        }
                    }

                    SimilarPanel {
                        width: parent.width
                        height: implicitHeight
                        visible: root.model.similar.length > 0
                        colors: colors
                        model: root.model
                        navigator: root.navigator
                        backdrop: backdrop
                        frost: frost
                        tracking: scroller.contentY
                    }
                }
            }
        }
    }

    // Loading and failure.
    DetailSkeleton {
        anchors.fill: parent
        visible: root.pending
        gutter: root.gutter
        heroHeight: root.heroHeight
        tone: colors.skeleton
    }

    Column {
        anchors.centerIn: parent
        visible: root.model.error.length > 0
        spacing: 14

        AppText {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Could not load this title: %1").arg(root.model.error)
            color: HaloTheme.palette.critical
            font.family: HaloTheme.sansFamily
            font.pixelSize: 14
            textFormat: Text.PlainText
        }

        // Back and forward keep a loaded visit as it is, so this is the
        // way to ask again after a dropped connection.
        Button {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Try again")
            onClicked: root.model.open(root.navigator.screen.type, root.navigator.screen.id)
        }
    }

    // Once the main button has scrolled away, a bar takes over the top.
    CompactBar {
        width: parent.width
        colors: colors
        model: root.model
        waitLabel: root.waitLabel
        gutter: root.gutter
        logoTreatment: root.heroLogo.treatment
        backdrop: stage
        // Only above the fold counts: a button below a short view is not
        // "scrolled past".
        shown: scroller.visible && root.playButtonPassed(scroller.contentY, hero.height)
        onOpenSources: root.openSheet("")
    }

    GlassRound {
        x: root.gutter
        y: 13
        controlSize: 38
        iconSize: 16
        colors: colors
        iconName: "back"
        Accessible.name: qsTr("Back")
        backdrop: stage
        onClicked: root.navigator.pop()
    }
}
