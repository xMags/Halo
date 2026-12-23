pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import Halo.App
import Halo.Ui

// The carousel at the top of Home (`.hero`, home.css): inset by the gutter
// with rounded corners, up to five backdrops crossfading under a scrim that
// is darkest behind the text, the picture fading out at the bottom into
// whatever is behind it. The text sits 40 px in, centred top to bottom, and
// rises in with each title. The active pip fills over a dwell, then the
// carousel moves on; it rests while the pointer is over it, and stops for
// good once a pip is chosen.
Item {
    id: root

    required property var titles
    required property real gutter
    required property real heroHeight
    required property real titleSize
    required property LibraryModel library
    /// How the current title's logo is drawn for the theme: `pending`,
    /// `original`, `inked` or `name` (`HeroLogoJudge`).
    required property HeroLogoJudge heroLogo

    readonly property int dwell: 6000
    property int index: 0
    /// Moves on by itself until a pip is chosen.
    property bool autoAdvance: true
    readonly property var current: titles.length > 0 ? titles[Math.min(index, titles.length - 1)] : null
    // The library's items are passed in so the binding reads them, and is
    // read again whenever the library changes.
    readonly property bool inLibrary: root.saved(current, library.items)
    readonly property real rating: current ? parseFloat(current.imdbRating || "") : NaN

    /// Whether `title` is in the library, whose current `items` are passed
    /// so a binding over this follows the library.
    function saved(title: var, items: var): bool {
        return title !== null && root.library.contains(title)
    }

    signal detailsRequested(var title)
    signal playRequested(var title)
    signal menuRequested(var title, real x, real y)

    /// The backdrop is drawn by its shader where shaders are built
    /// (`Artwork.exact`); elsewhere through a layer.
    readonly property bool exact: Artwork.exact
    readonly property real pixelRatio: PixelAlign.grid.ratio
    /// The frame in device pixels, which each backdrop is cut and scaled to.
    readonly property int deviceWidth: Math.max(1, Math.round(frame.width * pixelRatio))
    readonly property int deviceHeight: Math.max(1, Math.round(frame.height * pixelRatio))
    /// The current title's backdrop link.
    readonly property string wanted: current ? current.background || current.poster || "" : ""
    /// The current slide is in: its backdrop (if it has one) is in front, or
    /// failed to load and the slide goes without, and its logo has settled.
    /// Its text waits for this, then rises in.
    readonly property bool slideReady: current !== null && logo.settled
                                       && (wanted.length === 0 || (front.link === wanted && front.settled))
    readonly property BackdropSlot front: frontIsA ? slotA : slotB
    /// The current slide's text has risen: its time on screen has begun.
    readonly property bool slideShown: current !== null && risenFor === current.id
    /// The first slide has been ready: the carousel can be shown. Latched.
    property bool ready: false
    /// Which of the two slots is in front. A new backdrop loads in the other
    /// one, behind, and the two crossfade once it is ready, so the last
    /// picture stays up meanwhile.
    property bool frontIsA: true

    implicitHeight: heroHeight
    height: heroHeight
    onWantedChanged: placeBackdrop()
    // Home hands the same titles over again each time it refreshes (a
    // continue card's still arriving, say); only a different set starts the
    // carousel over.
    property string titleIds: ""
    onTitlesChanged: {
        const ids = titles.map(title => title.id || "").join(",")
        if (ids === titleIds)
            return
        titleIds = ids
        index = 0
        autoAdvance = true
        judgeLogo()
    }
    // A new slide's text hides until the slide is in, then rises in with it.
    // The slide whose text has risen, so the same slide never rises twice.
    property string risenFor: ""
    onCurrentChanged: {
        if (current && current.id === risenFor)
            return
        bodyRise.stop()
        body.opacity = 0
        Qt.callLater(riseIfReady)
    }
    onSlideReadyChanged: Qt.callLater(riseIfReady)
    // Called late: when `current` changes, the logo's and backdrop's links
    // that follow from it may not have been read again yet, and the slide
    // would look ready with the last slide's (or no slide's) values.
    function riseIfReady() {
        if (!slideReady || current.id === risenFor)
            return
        ready = true
        risenFor = current.id
        bodyRise.restart()
    }

    // Judged again whenever the logo or the theme changes.
    readonly property string logoUrl: current ? current.logo || "" : ""
    readonly property bool lightTheme: !root.HaloTheme.dark
    onLogoUrlChanged: judgeLogo()
    onLightThemeChanged: judgeLogo()
    Component.onCompleted: {
        titleIds = titles.map(title => title.id || "").join(",")
        judgeLogo()
        placeBackdrop()
    }
    function judgeLogo() {
        // Every slide's logo, so each is judged before its turn comes.
        heroLogo.prepare(titles.map(title => title.logo || ""), lightTheme)
        heroLogo.judge(logoUrl, lightTheme)
    }

    function placeBackdrop() {
        const front = frontIsA ? slotA : slotB
        const back = frontIsA ? slotB : slotA
        if (front.link === wanted)
            return
        // The first picture, or none at all: straight into the front.
        if (front.link.length === 0 || wanted.length === 0) {
            front.link = wanted
            return
        }
        back.link = wanted
        promoteBackdrop()
    }
    // The slot behind comes to the front once it holds the current backdrop.
    function promoteBackdrop() {
        const back = frontIsA ? slotB : slotA
        if (back.link === wanted && back.settled)
            frontIsA = !frontIsA
    }

    // One backdrop: a hidden picture the shader draws, or, without it, a
    // picture in the layer.
    component BackdropSlot: Image {
        /// The link it shows; the source asks for it at the frame's pixels.
        property string link: ""
        /// A picture of `link` is ready.
        readonly property bool shown: link.length > 0 && status === Image.Ready
        /// `link` is done loading, with a picture or without one: a backdrop
        /// that cannot be had must not hold the carousel up.
        readonly property bool settled: shown || (link.length > 0 && status === Image.Error)

        anchors.fill: parent
        visible: !root.exact
        source: link.length > 0
                ? "image://art/" + root.deviceWidth + "x" + root.deviceHeight + "/" + encodeURIComponent(link)
                : ""
        // A resized frame decodes again, keeping the last picture up.
        retainWhileLoading: true
        asynchronous: true
        cache: true
        // Exactly the frame's pixels: the nearest one is the right one.
        smooth: !root.exact
        onSettledChanged: root.promoteBackdrop()

        Behavior on opacity {
            NumberAnimation {
                duration: 400
            }
        }
    }

    // Every slide's backdrop, fetched ahead so each is ready by its turn.
    Repeater {
        model: root.titles

        Image {
            required property var modelData

            visible: false
            source: {
                const link = modelData.background || modelData.poster || ""
                return link.length > 0
                        ? "image://art/" + root.deviceWidth + "x" + root.deviceHeight + "/" + encodeURIComponent(link)
                        : ""
            }
            asynchronous: true
            cache: true
        }
    }

    /// Shows slide `target` (wrapping at either end) and stops the carousel
    /// moving on by itself, as choosing a pip does.
    function show(target) {
        if (titles.length < 2)
            return
        index = (target + titles.length) % titles.length
        autoAdvance = false
    }

    // Left and Right move between the slides while the carousel, or one of
    // its buttons, has the keyboard focus.
    activeFocusOnTab: true
    Accessible.role: Accessible.Pane
    Accessible.name: qsTr("Featured")
    Keys.onLeftPressed: event => {
        if (titles.length < 2) {
            event.accepted = false
            return
        }
        show(index - 1)
    }
    Keys.onRightPressed: event => {
        if (titles.length < 2) {
            event.accepted = false
            return
        }
        show(index + 1)
    }

    HoverHandler {
        id: hover
    }

    TapHandler {
        acceptedButtons: Qt.RightButton
        onTapped: eventPoint => {
            const at = root.mapToItem(null, eventPoint.position)
            root.menuRequested(root.current, at.x, at.y)
        }
    }

    Item {
        id: frame

        x: root.gutter
        width: parent.width - root.gutter * 2
        height: parent.height

        // The pictures under their scrim, in the rounded frame that fades
        // out toward the bottom so what is really behind the hero (the
        // shell's glows included) shows through in both themes. Each
        // picture is fetched at the frame's device pixels (`image://art`)
        // and drawn from them in one pass (`shaders/backdrop.frag`), so it
        // is as sharp as the screen allows; elsewhere the same items are
        // masked through a layer.
        Item {
            id: media

            anchors.fill: parent
            visible: false
            layer.enabled: !root.exact

            Rectangle {
                anchors.fill: parent
                color: HaloTheme.palette.placeholderArtStart
            }

            BackdropSlot {
                id: slotA

                opacity: root.frontIsA && shown ? 1 : 0
            }

            BackdropSlot {
                id: slotB

                opacity: !root.frontIsA && shown ? 1 : 0
            }

            // Darkest behind the text. Light keeps the art: its haze stays
            // behind the text and is gone by the middle.
            Rectangle {
                id: scrim

                anchors.fill: parent
                // A texture for the shader to draw over the pictures.
                layer.enabled: root.exact
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop {
                        position: 0
                        color: root.HaloTheme.palette.heroScrimStrong
                    }
                    GradientStop {
                        position: root.HaloTheme.dark ? 0 : 0.24
                        color: root.HaloTheme.palette.heroScrimStrong
                    }
                    GradientStop {
                        position: root.HaloTheme.dark ? 0.52 : 0.46
                        color: root.HaloTheme.palette.heroScrimSoft
                    }
                    GradientStop {
                        position: root.HaloTheme.dark ? 0.92 : 0.68
                        color: "transparent"
                    }
                }
            }
        }

        ShaderEffect {
            anchors.fill: parent
            visible: root.exact
            PixelAlign.enabled: true

            property variant pictureA: slotA
            property variant pictureB: slotB
            property variant scrim: scrim
            property size frame: Qt.size(width, height)
            property real radius: 8
            property real pixelRatio: root.pixelRatio
            property real fadeFrom: 0.5
            property color base: HaloTheme.palette.placeholderArtStart
            property real opacityA: slotA.opacity
            property real opacityB: slotB.opacity
            property real zoom: 1

            fragmentShader: "qrc:/qt/qml/Halo/Ui/shaders/backdrop.frag.qsb"
        }

        // Without the shader: the rounded frame, opaque to half way, fading
        // out by the bottom, masking the layer of pictures.
        Rectangle {
            id: mask

            anchors.fill: parent
            radius: 8
            visible: false
            layer.enabled: !root.exact
            gradient: Gradient {
                GradientStop {
                    position: 0
                    color: "black"
                }
                GradientStop {
                    position: 0.5
                    color: "black"
                }
                GradientStop {
                    position: 1
                    color: "transparent"
                }
            }
        }

        MultiEffect {
            anchors.fill: parent
            visible: !root.exact
            source: media
            maskEnabled: true
            maskSource: mask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1
        }

        Column {
            id: body

            x: 40
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(580, frame.width - 80)
            spacing: 10
            visible: root.current !== null
            // Hidden until its slide is in; `bodyRise` brings it in.
            opacity: 0
            transform: Translate {
                id: bodyLift
            }

            Kicker {
                accent: true
                text: qsTr("FEATURED")
            }

            // The title's logo, drawn as Halo Desktop's hero draws it: as
            // drawn, with its shadow, on the dark theme, where only a black
            // one takes the name's ink. On the light theme
            // a dark logo is drawn as is without the shadow (it would only
            // smudge on the pale side), a light one in the name's ink, and
            // a light picture or one that could not be judged gives way to
            // the name. Nothing shows while it is judged. The hidden items
            // here take no room in the column.
            TitleLogo {
                id: logo

                source: root.current ? root.current.logo || "" : ""
                treatment: root.heroLogo.treatment
                maxWidth: Math.min(380, body.width)
                maxHeight: root.titleSize * 2.4
                ink: HaloTheme.palette.textPrimary
                darkGround: root.HaloTheme.dark
                shadow: root.HaloTheme.dark
                visible: drawn
            }

            AppText {
                width: parent.width
                visible: logo.settled && !logo.drawn
                text: root.current ? root.current.name : ""
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                color: HaloTheme.palette.textPrimary
                font.family: HaloTheme.displayFamily
                font.pixelSize: root.titleSize
                font.weight: Font.DemiBold
                font.letterSpacing: -0.36
                lineHeightMode: Text.FixedHeight
                lineHeight: Math.round(root.titleSize * 1.1)
                textFormat: Text.PlainText
            }

            Row {
                readonly property string year: root.current ? root.current.releaseInfo || "" : ""

                spacing: 10
                visible: root.rating > 0 || year.length > 0

                RatingLabel {
                    id: rating

                    anchors.verticalCenter: parent.verticalCenter
                    visible: root.rating > 0
                    rating: root.current ? root.current.imdbRating || "" : ""
                    color: HaloTheme.palette.caution
                    pixelSize: 15
                }

                AppText {
                    visible: root.rating > 0 && parent.year.length > 0
                    text: "·"
                    color: HaloTheme.palette.textQuaternary
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 15
                }

                AppText {
                    visible: text.length > 0
                    text: parent.year
                    color: HaloTheme.palette.textSecondary
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 15
                    textFormat: Text.PlainText
                }
            }

            AppText {
                width: Math.min(parent.width, 520)
                visible: text.length > 0
                text: root.current ? root.current.description || "" : ""
                maximumLineCount: 3
                wrapMode: Text.Wrap
                elide: Text.ElideRight
                lineHeightMode: Text.FixedHeight
                lineHeight: Math.round(16 * 1.45)
                color: HaloTheme.palette.textPrimary
                font.family: HaloTheme.sansFamily
                font.pixelSize: 16
                textFormat: Text.PlainText
            }

            Row {
                topPadding: 10
                spacing: 10

                Button {
                    kind: Button.Kind.Accent
                    controlHeight: 36
                    iconName: "play"
                    text: root.current && root.current.type === "series" ? qsTr("Choose episode") : qsTr("Play")
                    onClicked: root.playRequested(root.current)
                }

                Button {
                    controlHeight: 36
                    text: qsTr("Details")
                    onClicked: root.detailsRequested(root.current)
                }

                Button {
                    controlHeight: 36
                    iconName: root.inLibrary ? "starFilled" : "star"
                    iconColor: root.inLibrary ? HaloTheme.palette.caution : HaloTheme.palette.textPrimary
                    text: root.inLibrary ? qsTr("In library") : qsTr("Add to library")
                    onClicked: root.library.toggle(root.current)
                }
            }
        }

        // The carousel itself has the keyboard focus (Tab, then the arrows).
        FocusRing {
            controlRadius: 8
            visible: root.activeFocus
        }

        // The pips, centred under the text; the active one widens into a
        // track its fill crosses over one dwell.
        Row {
            visible: root.titles.length > 1
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 14
            spacing: 8

            Repeater {
                model: root.titles.length

                Rectangle {
                    id: pip

                    required property int index
                    readonly property bool active: index === root.index

                    width: active ? 28 : 8
                    height: 6
                    radius: 3
                    clip: true
                    color: pipHover.hovered && !active ? HaloTheme.palette.textTertiary
                                                       : HaloTheme.palette.textQuaternary
                    Accessible.role: Accessible.PageTab
                    Accessible.name: qsTr("Show %1").arg(root.titles[index] ? root.titles[index].name : "")

                    Behavior on width {
                        NumberAnimation {
                            duration: 300
                        }
                    }

                    Rectangle {
                        visible: pip.active
                        width: parent.width * (root.autoAdvance ? fill.progress : 1)
                        height: parent.height
                        radius: 3
                        color: HaloTheme.palette.textPrimary
                    }

                    QtObject {
                        id: fill

                        property real progress: 0
                        // A slide's time starts once it is in, not while it loads.
                        readonly property bool counting: pip.active && root.autoAdvance
                                                         && root.titles.length > 1 && root.slideShown
                        onCountingChanged: {
                            if (counting)
                                progress = 0
                        }
                    }

                    // The fill steps 20 times a second, not every frame: an
                    // animation would redraw the whole window at the display's
                    // rate (180 Hz here) for a bar that grows a few pixels a
                    // second. Its edge is antialiased, so sub-pixel steps
                    // still read as smooth. Held while hovered or while Home
                    // is hidden behind another page.
                    Timer {
                        id: dwellTick

                        property double last: 0

                        interval: 50
                        repeat: true
                        running: fill.counting && !hover.hovered && root.visible
                        onRunningChanged: last = Date.now()
                        onTriggered: {
                            const now = Date.now()
                            // Capped, so a tick held up by a busy moment does not jump the fill.
                            fill.progress = Math.min(1, fill.progress + Math.min(now - last, 200) / root.dwell)
                            last = now
                            if (fill.progress >= 1)
                                root.index = (root.index + 1) % root.titles.length
                        }
                    }

                    HoverHandler {
                        id: pipHover

                        cursorShape: Qt.PointingHandCursor
                    }

                    TapHandler {
                        onTapped: root.show(pip.index)
                    }
                }
            }
        }
    }

    // The text arrives with its picture: in over the crossfade, from 6 px.
    Rise {
        id: bodyRise

        target: body
        shift: bodyLift
        distance: 6
        duration: 400
    }
}
