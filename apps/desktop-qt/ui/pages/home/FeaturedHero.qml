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
    readonly property bool inLibrary: {
        // Read again whenever the library changes.
        void library.items
        return current !== null && library.contains(current)
    }
    readonly property real rating: current ? parseFloat(current.imdbRating || "") : NaN

    signal detailsRequested(var title)
    signal playRequested(var title)
    signal menuRequested(var title, real x, real y)

    implicitHeight: heroHeight
    height: heroHeight
    onTitlesChanged: {
        index = 0
        autoAdvance = true
        judgeLogo()
    }
    onCurrentChanged: if (current) bodyRise.restart()

    // Judged again whenever the logo or the theme changes.
    readonly property string logoUrl: current ? current.logo || "" : ""
    readonly property bool lightTheme: !root.HaloTheme.dark
    onLogoUrlChanged: judgeLogo()
    onLightThemeChanged: judgeLogo()
    Component.onCompleted: judgeLogo()
    function judgeLogo() {
        // Every slide's logo, so each is judged before its turn comes.
        heroLogo.prepare(titles.map(title => title.logo || ""), lightTheme)
        heroLogo.judge(logoUrl, lightTheme)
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

        // The pictures, masked so their fade reveals what is really behind
        // the hero (the shell's glows included) in both themes.
        Item {
            id: media

            anchors.fill: parent
            visible: false
            layer.enabled: true

            Rectangle {
                anchors.fill: parent
                color: HaloTheme.palette.placeholderArtStart
            }

            Repeater {
                model: root.titles

                // Plain pictures: a layered frame inside this hidden, layered
                // item would never be drawn.
                Image {
                    required property var modelData
                    required property int index

                    anchors.fill: parent
                    source: modelData.background || modelData.poster || ""
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    cache: true
                    opacity: index === root.index && status === Image.Ready ? 1 : 0

                    Behavior on opacity {
                        NumberAnimation {
                            duration: 400
                        }
                    }
                }
            }

            // Darkest behind the text. Light keeps the art: its haze stays
            // behind the text and is gone by the middle.
            Rectangle {
                anchors.fill: parent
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

        // The rounded frame, opaque to half way, fading out by the bottom.
        Rectangle {
            id: mask

            anchors.fill: parent
            radius: 8
            visible: false
            layer.enabled: true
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
            transform: Translate {
                id: bodyLift
            }

            Kicker {
                accent: true
                text: qsTr("FEATURED")
            }

            // The title's logo, drawn as Halo Desktop's hero draws it: as
            // drawn, with its shadow, on the dark theme. On the light theme
            // a dark logo is drawn as is without the shadow (it would only
            // smudge on the pale side), a light one in the name's ink, and
            // a light picture or one that could not be judged gives way to
            // the name. Nothing shows while it is judged. The hidden items
            // here take no room in the column.
            Image {
                id: logo

                readonly property string treatment: root.heroLogo.treatment
                readonly property bool pending: treatment === "pending"
                readonly property bool drawn: status === Image.Ready && !pending && treatment !== "name"
                readonly property real fit: Math.min(Math.min(380, body.width) / Math.max(1, implicitWidth),
                                                     root.titleSize * 2.4 / Math.max(1, implicitHeight))

                width: implicitWidth * fit
                height: implicitHeight * fit
                visible: false
                source: root.current ? root.current.logo || "" : ""
                asynchronous: true
                mipmap: true
            }

            MultiEffect {
                width: logo.width
                height: logo.height
                visible: logo.drawn && logo.treatment !== "inked"
                source: logo
                shadowEnabled: root.HaloTheme.dark
                shadowColor: Qt.rgba(0, 0, 0, 0.5)
                shadowVerticalOffset: 4
                shadowBlur: 1
                blurMax: 24
            }

            // The logo's shape in the name's ink.
            Rectangle {
                id: ink

                width: logo.width
                height: logo.height
                visible: false
                layer.enabled: true
                color: HaloTheme.palette.textPrimary
            }

            ShaderEffectSource {
                id: logoMask

                width: logo.width
                height: logo.height
                visible: false
                sourceItem: logo
                hideSource: false
            }

            MultiEffect {
                width: logo.width
                height: logo.height
                visible: logo.drawn && logo.treatment === "inked"
                source: ink
                maskEnabled: true
                maskSource: logoMask
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1
            }

            AppText {
                width: parent.width
                visible: !logo.drawn && !logo.pending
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

                AppText {
                    id: rating

                    visible: root.rating > 0
                    text: "★ " + (root.current ? (root.current.imdbRating || "").trim() : "")
                    color: HaloTheme.palette.caution
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 15
                    textFormat: Text.PlainText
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
                    }

                    NumberAnimation {
                        id: dwellRun

                        target: fill
                        property: "progress"
                        from: 0
                        to: 1
                        duration: root.dwell
                        running: pip.active && root.autoAdvance && root.titles.length > 1
                        paused: running && hover.hovered
                        onFinished: root.index = (root.index + 1) % root.titles.length
                    }

                    HoverHandler {
                        id: pipHover

                        cursorShape: Qt.PointingHandCursor
                    }

                    TapHandler {
                        onTapped: {
                            root.index = pip.index
                            root.autoAdvance = false
                        }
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
