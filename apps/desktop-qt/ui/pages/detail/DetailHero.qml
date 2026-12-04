pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import Halo.App
import Halo.Ui

// The top of the title page (`.dh` in detail.css): over the pinned art, the
// logo or name, the facts line, the synopsis, the main button with the round
// library, download and trailer buttons, and the progress line; "Ways to
// watch" beside it on a wide column. Everything rises in, staggered, when a
// title arrives.
Item {
    id: root

    required property DetailPalette colors
    required property DetailModel model
    required property SourcesModel availability
    /// The page's horizontal gutter (32, 48 or 56 by width).
    required property real gutter
    /// What the round buttons' glass frosts, and the scroll that moves them.
    property Item backdrop: null
    property var tracking: null
    /// How the logo is drawn (HeroLogoJudge): `pending`, `original`,
    /// `inked` or `name`.
    property string logoTreatment: "original"
    /// The main button, for the compact bar to watch.
    readonly property alias playButton: play

    signal openSources()

    readonly property var title: model.title
    readonly property real imdb: parseFloat(title.imdbRating || "")
    readonly property bool rated: !isNaN(imdb) && imdb > 0
    readonly property var best: (availability.availability.groups || [])[0]
    readonly property int sourceCount: availability.availability.total || 0

    /// Plays the entrance again; the page calls it when a title arrives.
    function enter() {
        riseTitle.restart()
        riseFacts.restart()
        riseSynopsis.restart()
        riseActions.restart()
        riseProgress.restart()
        riseWatch.restart()
    }

    Item {
        id: inner

        anchors.fill: parent
        anchors.leftMargin: root.gutter
        anchors.rightMargin: root.gutter
        anchors.topMargin: 72
        anchors.bottomMargin: 40

        Column {
            id: body

            anchors.bottom: parent.bottom
            width: Math.min(560, inner.width - (watch.visible ? watch.width + 40 : 0))

            // The logo art when the add-on has one, else the name. On the
            // light page a light logo is drawn in the page's ink, and a light
            // picture gives way to the name; nothing shows while it is judged.
            Item {
                id: titleArt

                readonly property bool pending: root.logoTreatment === "pending"
                readonly property bool drawn: logo.shown && !pending && root.logoTreatment !== "name"

                width: parent.width
                height: drawn ? logo.height : (pending ? 0 : name.implicitHeight)
                transform: Translate { id: liftTitle }

                Image {
                    id: logo

                    readonly property bool shown: status === Image.Ready
                    readonly property real fit: Math.min(Math.min(440, parent.width) / Math.max(1, implicitWidth),
                                                         120 / Math.max(1, implicitHeight))

                    width: implicitWidth * fit
                    height: implicitHeight * fit
                    visible: false
                    source: root.title.logo || ""
                    asynchronous: true
                    fillMode: Image.Stretch
                    smooth: true
                    mipmap: true
                }

                MultiEffect {
                    width: logo.width
                    height: logo.height
                    visible: titleArt.drawn && root.logoTreatment !== "inked"
                    source: logo
                    shadowEnabled: root.colors.shadowTitle
                    shadowColor: Qt.rgba(0, 0, 0, 0.5)
                    shadowVerticalOffset: 4
                    shadowHorizontalOffset: 0
                    shadowBlur: 1
                    blurMax: 24
                }

                // The logo's shape in the page's ink.
                Rectangle {
                    id: ink

                    width: logo.width
                    height: logo.height
                    visible: false
                    layer.enabled: true
                    color: root.colors.ink
                }

                MultiEffect {
                    width: logo.width
                    height: logo.height
                    visible: titleArt.drawn && root.logoTreatment === "inked"
                    source: ink
                    maskEnabled: true
                    maskSource: logoMask
                    maskThresholdMin: 0.5
                    maskSpreadAtMin: 1
                }

                ShaderEffectSource {
                    id: logoMask

                    width: logo.width
                    height: logo.height
                    visible: false
                    sourceItem: logo
                    hideSource: false
                }

                AppText {
                    id: name

                    width: parent.width
                    visible: !titleArt.drawn && !titleArt.pending
                    text: root.title.name || ""
                    wrapMode: Text.Wrap
                    color: root.colors.ink
                    font.family: HaloTheme.displayFamily
                    font.pixelSize: 44
                    font.weight: Font.DemiBold
                    lineHeightMode: Text.FixedHeight
                    lineHeight: Math.round(font.pixelSize * 1.08)
                    textFormat: Text.PlainText
                    style: root.colors.shadowTitle ? Text.Raised : Text.Normal
                    styleColor: Qt.rgba(0, 0, 0, 0.35)
                }
            }

            // Year, seasons or runtime, genres, certificate and IMDb rating.
            Flow {
                id: facts

                width: parent.width
                topPadding: 18
                spacing: 0
                transform: Translate { id: liftFacts }

                Repeater {
                    model: root.title.facts || []

                    Row {
                        id: fact

                        required property string modelData
                        required property int index

                        height: 22

                        AppText {
                            visible: fact.index > 0
                            anchors.verticalCenter: parent.verticalCenter
                            leftPadding: 9
                            rightPadding: 9
                            text: "·"
                            color: root.colors.ink40
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 14
                        }

                        AppText {
                            anchors.verticalCenter: parent.verticalCenter
                            text: fact.modelData
                            color: root.colors.ink74
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 14
                            font.features: { "tnum": 1 }
                            textFormat: Text.PlainText
                        }
                    }
                }

                Row {
                    visible: (root.title.ageRating || "").length > 0
                    height: 22

                    AppText {
                        anchors.verticalCenter: parent.verticalCenter
                        leftPadding: 9
                        rightPadding: 9
                        text: "·"
                        color: root.colors.ink40
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 14
                    }

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: cert.implicitWidth + 12
                        height: cert.implicitHeight + 2
                        radius: 4
                        color: "transparent"
                        border.width: PixelAlign.pixels(1)
                        PixelAlign.enabled: true
                        border.color: root.colors.certStroke

                        AppText {
                            id: cert

                            anchors.centerIn: parent
                            text: root.title.ageRating || ""
                            color: root.colors.ink74
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 12
                            textFormat: Text.PlainText
                        }
                    }
                }

                Row {
                    visible: root.rated
                    height: 22
                    spacing: 6

                    AppText {
                        anchors.verticalCenter: parent.verticalCenter
                        leftPadding: 9
                        rightPadding: 3
                        text: "·"
                        color: root.colors.ink40
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 14
                    }

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: imdbMark.implicitWidth + 8
                        height: imdbMark.implicitHeight + 2
                        radius: 3
                        color: "#f5c518"

                        AppText {
                            id: imdbMark

                            anchors.centerIn: parent
                            text: "IMDb"
                            color: "#0b0b0d"
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 10
                            font.weight: Font.ExtraBold
                            textFormat: Text.PlainText
                        }
                    }

                    AppText {
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.title.imdbRating || ""
                        color: root.colors.ink74
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 14
                        font.features: { "tnum": 1 }
                        textFormat: Text.PlainText
                    }
                }
            }

            AppText {
                id: synopsis

                width: parent.width
                visible: text.length > 0
                topPadding: 14
                text: root.title.description || ""
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
                lineHeightMode: Text.FixedHeight
                lineHeight: Math.round(font.pixelSize * 1.6)
                color: root.colors.ink86
                font.family: HaloTheme.sansFamily
                font.pixelSize: 15
                textFormat: Text.PlainText
                transform: Translate { id: liftSynopsis }
            }

            Row {
                id: actions

                topPadding: 28
                spacing: 12
                transform: Translate { id: liftActions }

                PlaySlab {
                    id: play

                    objectName: "playButton"
                    colors: root.colors
                    text: root.model.playLabel
                    onClicked: root.openSources()
                }

                GlassRound {
                    colors: root.colors
                    backdrop: root.backdrop
                    tracking: root.tracking
                    on: root.model.inLibrary
                    iconName: root.model.inLibrary ? "check" : "star"
                    tip: root.model.inLibrary ? qsTr("In library") : qsTr("Add to library")
                    onClicked: root.model.toggleLibrary()
                }

                GlassRound {
                    colors: root.colors
                    backdrop: root.backdrop
                    tracking: root.tracking
                    iconName: "downloads"
                    tip: qsTr("Download")
                    onClicked: root.openSources()
                }

                GlassRound {
                    visible: (root.title.trailer || "").length > 0
                    colors: root.colors
                    backdrop: root.backdrop
                    tracking: root.tracking
                    iconName: "video"
                    tip: qsTr("Trailer on YouTube")
                    onClicked: Qt.openUrlExternally(root.title.trailer)
                }
            }

            // How far in, and what the best source is.
            Row {
                id: progress

                topPadding: 16
                height: 16 + 24
                spacing: 12
                transform: Translate { id: liftProgress }

                Rectangle {
                    visible: root.model.playTimeLeft.length > 0
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.verticalCenterOffset: 8
                    width: 160
                    height: 4
                    radius: 2
                    color: root.colors.barTrack
                    clip: true

                    Rectangle {
                        width: parent.width * root.model.playProgress
                        height: parent.height
                        radius: 2
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0; color: root.colors.barFrom }
                            GradientStop { position: 1; color: root.colors.barTo }
                        }
                    }
                }

                AppText {
                    visible: root.model.playTimeLeft.length > 0
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.verticalCenterOffset: 8
                    text: root.model.playTimeLeft
                    color: root.colors.ink72
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 13
                    textFormat: Text.PlainText
                }

                AppText {
                    visible: root.model.playTimeLeft.length > 0 && root.best !== undefined
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.verticalCenterOffset: 8
                    text: "·"
                    color: root.colors.ink40
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 13
                }

                QualityMedal {
                    visible: root.best !== undefined
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.verticalCenterOffset: 8
                    size: QualityMedal.Size.Small
                    plate: root.best ? root.best.plate : ""
                    tag: root.best ? root.best.tag : ""
                    finish: root.best ? root.best.finish : "plain"
                }

                AppText {
                    id: sourcesLink

                    visible: root.best !== undefined
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.verticalCenterOffset: 8
                    text: root.sourceCount === 1 ? qsTr("1 source") : qsTr("%1 sources").arg(root.sourceCount)
                    color: linkHover.hovered ? root.colors.ink : root.colors.ink72
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 13
                    textFormat: Text.PlainText

                    Rectangle {
                        anchors.top: parent.bottom
                        width: parent.width
                        height: PixelAlign.hairline
                        PixelAlign.enabled: true
                        color: root.colors.linkLine
                    }

                    HoverHandler {
                        id: linkHover

                        cursorShape: Qt.PointingHandCursor
                    }

                    TapHandler {
                        onTapped: root.openSources()
                    }
                }
            }
        }

        WaysToWatch {
            id: watch

            anchors.right: parent.right
            anchors.bottom: parent.bottom
            width: 340
            height: implicitHeight
            // On a narrow column the panel steps aside.
            visible: root.width > 940
            colors: root.colors
            availability: root.availability
            backdrop: root.backdrop
            tracking: root.tracking
            onBrowse: root.openSources()
            transform: Translate { id: liftWatch }
        }
    }

    Rise { id: riseTitle; target: titleArt; shift: liftTitle; delay: 0 }
    Rise { id: riseFacts; target: facts; shift: liftFacts; delay: 60 }
    Rise { id: riseSynopsis; target: synopsis; shift: liftSynopsis; delay: 120 }
    Rise { id: riseActions; target: actions; shift: liftActions; delay: 180 }
    Rise { id: riseProgress; target: progress; shift: liftProgress; delay: 240 }
    Rise { id: riseWatch; target: watch; shift: liftWatch; delay: 200 }
}
