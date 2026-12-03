pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import Halo.App
import Halo.Ui

// The title page: the title's art fills the top with its name, facts and the
// main action over it, and runs on behind the whole page blurred; below, the
// episodes of a series, the cast and what the add-on says about it.
Item {
    id: root

    required property DetailModel model
    required property SourcesModel availability
    required property Navigator navigator
    required property ContextMenu contextMenu
    required property Breakpoints breakpoints

    readonly property real gutter: breakpoints.gutter
    readonly property var title: model.title

    // The page can be reached before it exists (a title opened at start-up),
    // so it also looks at where the app already is.
    Component.onCompleted: {
        const screen = navigator.screen
        if (screen.name === "detail")
            model.open(screen.type, screen.id)
    }

    // What the title is available as: asked once per video the page settles on.
    property string askedFor: ""

    Connections {
        target: root.model

        function onChanged() {
            const subject = root.model.sheetSubject("")
            if (subject.videoId === undefined || subject.videoId.length === 0)
                return
            const key = subject.type + ":" + subject.videoId
            if (key === root.askedFor)
                return
            root.askedFor = key
            root.availability.load(subject)
        }
    }

    function openSheet(videoId) {
        navigator.openSheet(model.sheetSubject(videoId))
    }

    // The art, blurred, behind everything, under a scrim into the page.
    ArtImage {
        id: backdrop

        anchors.fill: parent
        radius: 0
        source: root.title.background || ""
        visible: false
    }

    MultiEffect {
        anchors.fill: parent
        source: backdrop
        blurEnabled: true
        blur: 1
        blurMax: 48
        opacity: 0.55
    }

    Rectangle {
        anchors.fill: parent
        color: HaloTheme.palette.window
        opacity: 0.55
    }

    Flickable {
        id: scroller

        anchors.fill: parent
        contentWidth: width
        contentHeight: column.height + 64
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        Column {
            id: column

            width: scroller.width
            spacing: 28

            // The hero: the art at the top, fading into the page.
            Item {
                width: parent.width
                height: Math.max(root.breakpoints.heroHeight + 60, body.height + 140)

                ArtImage {
                    anchors.fill: parent
                    radius: 0
                    source: root.title.background || ""
                }

                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        GradientStop {
                            position: 0
                            color: HaloTheme.palette.heroScrimSoft
                        }
                        GradientStop {
                            position: 0.6
                            color: HaloTheme.palette.heroScrimStrong
                        }
                        GradientStop {
                            position: 1
                            color: "transparent"
                        }
                    }
                }

                Column {
                    id: body

                    // Over the art, which is dark in both themes.
                    HaloTheme.scheme: HaloTheme.Dark
                    anchors.left: parent.left
                    anchors.leftMargin: root.gutter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 24
                    width: Math.min(parent.width - root.gutter * 2, 620)
                    spacing: 12

                    Image {
                        id: logo

                        visible: status === Image.Ready
                        source: root.title.logo || ""
                        asynchronous: true
                        fillMode: Image.PreserveAspectFit
                        width: Math.min(sourceSize.width, 360)
                        height: Math.min(sourceSize.height * width / Math.max(1, sourceSize.width), 120)
                        horizontalAlignment: Image.AlignLeft
                    }

                    Label {
                        width: parent.width
                        visible: !logo.visible
                        text: root.title.name || ""
                        wrapMode: Text.Wrap
                        font.family: HaloTheme.displayFamily
                        font.pixelSize: root.breakpoints.heroTitleSize
                        font.weight: Font.ExtraBold
                    }

                    Row {
                        spacing: 10

                        Label {
                            text: (root.title.facts || []).join("  ·  ")
                            font.pixelSize: 14
                            color: HaloTheme.palette.textSecondary
                        }

                        Label {
                            visible: (root.title.ageRating || "").length > 0
                            text: root.title.ageRating || ""
                            font.pixelSize: 12
                            color: HaloTheme.palette.textSecondary
                        }

                        Label {
                            visible: (root.title.imdbRating || "").length > 0
                            text: "IMDb " + (root.title.imdbRating || "")
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            color: HaloTheme.palette.caution
                        }
                    }

                    Label {
                        width: parent.width
                        visible: text.length > 0
                        text: root.title.description || ""
                        wrapMode: Text.Wrap
                        maximumLineCount: 4
                        elide: Text.ElideRight
                        font.pixelSize: 14
                        color: HaloTheme.palette.textSecondary
                    }

                    Row {
                        spacing: 10

                        Button {
                            id: heroPlay

                            objectName: "playButton"
                            kind: Button.Kind.Accent
                            controlHeight: 40
                            iconName: "play"
                            text: root.model.playLabel
                            onClicked: root.openSheet("")
                        }

                        IconButton {
                            controlSize: 40
                            iconName: root.model.inLibrary ? "check" : "star"
                            Accessible.name: root.model.inLibrary ? qsTr("In library") : qsTr("Add to library")
                            onClicked: root.model.toggleLibrary()
                        }

                        IconButton {
                            controlSize: 40
                            iconName: "downloads"
                            Accessible.name: qsTr("Download")
                            onClicked: root.openSheet("")
                        }

                        IconButton {
                            visible: (root.title.trailer || "").length > 0
                            controlSize: 40
                            iconName: "video"
                            Accessible.name: qsTr("Watch the trailer on YouTube")
                            onClicked: Qt.openUrlExternally(root.title.trailer)
                        }
                    }

                    // Ways to watch: how many sources come in each quality.
                    Surface {
                        id: ways

                        readonly property var tiers: [
                            { label: qsTr("4K"), count: root.availability.filterCounts[1] || 0 },
                            { label: qsTr("Full HD"), count: root.availability.filterCounts[2] || 0 },
                            { label: qsTr("HD"), count: root.availability.filterCounts[3] || 0 }
                        ]
                        readonly property int most: Math.max(1, tiers[0].count, tiers[1].count, tiers[2].count)

                        width: Math.min(340, parent.width)
                        height: waysColumn.height + 24
                        fill: HaloTheme.palette.cardFill
                        stroke: HaloTheme.palette.cardStroke

                        Column {
                            id: waysColumn

                            x: 14
                            y: 12
                            width: parent.width - 28
                            spacing: 8

                            Kicker { text: qsTr("WAYS TO WATCH") }

                            Row {
                                visible: root.availability.loading
                                spacing: 8

                                Spinner { size: 14 }
                                Label {
                                    text: qsTr("Asking your add-ons…")
                                    font.pixelSize: 13
                                    color: HaloTheme.palette.textSecondary
                                }
                            }

                            Repeater {
                                model: root.availability.loading ? [] : ways.tiers

                                Item {
                                    id: tier

                                    required property var modelData

                                    visible: modelData.count > 0
                                    width: waysColumn.width
                                    height: visible ? 22 : 0

                                    Label {
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 64
                                        text: tier.modelData.label
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                    }

                                    Rectangle {
                                        x: 72
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: parent.width - 72 - 90
                                        height: 6
                                        radius: 3
                                        color: HaloTheme.palette.controlStrongStroke

                                        Rectangle {
                                            width: Math.max(6, parent.width * tier.modelData.count / ways.most)
                                            height: parent.height
                                            radius: 3
                                            color: HaloTheme.palette.accent
                                        }
                                    }

                                    MonoLabel {
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: tier.modelData.count === 1 ? qsTr("1 source")
                                                                          : qsTr("%1 sources").arg(tier.modelData.count)
                                    }
                                }
                            }

                            Label {
                                visible: !root.availability.loading && (root.availability.filterCounts[0] || 0) === 0
                                width: parent.width
                                wrapMode: Text.WordWrap
                                font.pixelSize: 13
                                color: HaloTheme.palette.textSecondary
                                text: root.availability.failedAddons > 0
                                    ? qsTr("Your add-ons could not be reached.")
                                    : qsTr("No add-on offers streams for this title.")
                            }

                            LinkButton {
                                visible: !root.availability.loading && (root.availability.filterCounts[0] || 0) > 0
                                text: qsTr("Browse all sources")
                                onClicked: root.openSheet("")
                            }
                        }
                    }

                    Rectangle {
                        visible: root.model.playProgress > 0
                        width: 220
                        height: 3
                        radius: 1.5
                        color: HaloTheme.palette.controlStrongStroke

                        Rectangle {
                            width: parent.width * root.model.playProgress
                            height: parent.height
                            radius: 1.5
                            color: HaloTheme.palette.accent
                        }
                    }
                }
            }

            // Episodes of a series.
            Item {
                x: root.gutter
                width: parent.width - root.gutter * 2
                height: episodesColumn.height
                visible: root.title.isSeries === true

                Column {
                    id: episodesColumn

                    width: parent.width
                    spacing: 12

                    Row {
                        spacing: 14

                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Episodes")
                            font.pixelSize: 20
                            font.weight: Font.DemiBold
                        }

                        Segmented {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: root.model.seasons.length > 1
                            labels: root.model.seasons.map(s => s === 0 ? qsTr("Specials") : qsTr("Season %1").arg(s))
                            currentIndex: Math.max(0, root.model.seasons.indexOf(root.model.season))
                            onActivated: index => root.model.showSeason(root.model.seasons[index])
                        }
                    }

                    Repeater {
                        model: root.model.episodes

                        Rectangle {
                            id: episode

                            required property var modelData

                            width: episodesColumn.width
                            height: 84
                            radius: 8
                            color: hover.hovered ? HaloTheme.palette.subtleHover : HaloTheme.palette.cardFill
                            border.width: 1
                            border.color: modelData.current ? HaloTheme.palette.accent : HaloTheme.palette.cardStroke

                            HoverHandler {
                                id: hover
                            }

                            TapHandler {
                                onTapped: root.openSheet(episode.modelData.id)
                            }

                            TapHandler {
                                acceptedButtons: Qt.RightButton
                                onTapped: eventPoint => {
                                    const at = episode.mapToItem(null, eventPoint.position)
                                    root.contextMenu.openAt(at.x, at.y, [
                                        {
                                            label: qsTr("Play"),
                                            icon: "play",
                                            action: () => root.openSheet(episode.modelData.id)
                                        },
                                        { separator: true },
                                        episode.modelData.watched
                                            ? { label: qsTr("Mark as unwatched"), icon: "undo", action: () => root.model.markUnwatched(episode.modelData.id) }
                                            : { label: qsTr("Mark as watched"), icon: "check", action: () => root.model.markWatched(episode.modelData.id) },
                                        {
                                            label: qsTr("Mark earlier episodes as watched"),
                                            icon: "checkList",
                                            action: () => root.model.markEarlierWatched(episode.modelData.id)
                                        }
                                    ])
                                }
                            }

                            ArtImage {
                                x: 8
                                y: 8
                                width: 112
                                height: 68
                                radius: 6
                                source: episode.modelData.thumbnail || ""
                                label: episode.modelData.tag
                            }

                            Column {
                                x: 132
                                anchors.verticalCenter: parent.verticalCenter
                                width: parent.width - 132 - 80
                                spacing: 4

                                Label {
                                    width: parent.width
                                    elide: Text.ElideRight
                                    text: episode.modelData.number + ". " + (episode.modelData.title || qsTr("Episode %1").arg(episode.modelData.number))
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                }

                                Label {
                                    width: parent.width
                                    elide: Text.ElideRight
                                    maximumLineCount: 2
                                    wrapMode: Text.Wrap
                                    text: episode.modelData.overview || ""
                                    font.pixelSize: 12
                                    color: HaloTheme.palette.textSecondary
                                }

                                MonoLabel {
                                    text: episode.modelData.released || ""
                                }
                            }

                            Icon {
                                anchors.right: parent.right
                                anchors.rightMargin: 18
                                anchors.verticalCenter: parent.verticalCenter
                                visible: episode.modelData.watched
                                name: "check"
                                size: 18
                                color: HaloTheme.palette.success
                            }

                            Rectangle {
                                x: 8
                                y: 72
                                width: 112 * (episode.modelData.progress || 0)
                                height: 3
                                visible: episode.modelData.progress > 0
                                color: HaloTheme.palette.accent
                            }
                        }
                    }
                }
            }

            // Cast and crew.
            Column {
                x: root.gutter
                width: parent.width - root.gutter * 2
                visible: root.model.credits.length > 0
                spacing: 12

                Label {
                    text: qsTr("Cast")
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                }

                ListView {
                    width: parent.width
                    height: 150
                    orientation: ListView.Horizontal
                    spacing: 14
                    clip: true
                    model: root.model.credits

                    delegate: Item {
                        id: person

                        required property var modelData

                        width: 100
                        height: 150

                        Rectangle {
                            width: 84
                            height: 84
                            radius: 42
                            anchors.horizontalCenter: parent.horizontalCenter
                            color: HaloTheme.palette.cardFill
                            clip: true

                            ArtImage {
                                anchors.fill: parent
                                radius: 42
                                source: person.modelData.photo || ""
                            }
                        }

                        Label {
                            y: 92
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: person.modelData.name
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }

                        Label {
                            y: 112
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: person.modelData.role || ""
                            font.pixelSize: 11
                            color: HaloTheme.palette.textSecondary
                        }
                    }
                }
            }

            // More like this.
            Shelf {
                x: root.gutter
                width: parent.width - root.gutter * 2
                visible: root.model.similar.length > 0
                title: qsTr("More like this")
                source: root.model.similarGenre

                Repeater {
                    model: root.model.similar

                    PosterCard {
                        required property var modelData

                        width: root.breakpoints.posterWidth
                        title: modelData.name || ""
                        metaLine: modelData.releaseInfo || ""
                        poster: modelData.poster || ""
                        onClicked: root.navigator.push({ name: "detail", type: modelData.type, id: modelData.id })
                        onContextMenuRequested: (x, y, keyboard) => {
                            const at = mapToItem(null, x, y)
                            root.navigator.showTitleMenu(modelData, at.x, at.y, keyboard)
                        }
                    }
                }
            }

            // About.
            Column {
                x: root.gutter
                width: parent.width - root.gutter * 2
                visible: root.model.about.length > 0
                spacing: 10

                Label {
                    text: qsTr("About")
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                }

                Repeater {
                    model: root.model.about

                    Row {
                        id: aboutRow

                        required property var modelData

                        spacing: 16

                        MonoLabel {
                            width: 100
                            text: aboutRow.modelData.label.toUpperCase()
                        }

                        Label {
                            width: column.width - root.gutter * 2 - 116
                            wrapMode: Text.Wrap
                            text: aboutRow.modelData.value
                            font.pixelSize: 14
                        }
                    }
                }
            }
        }
    }

    // Loading and failure.
    Skeleton {
        anchors.fill: parent
        visible: root.model.loading
    }

    Label {
        anchors.centerIn: parent
        visible: root.model.error.length > 0
        text: qsTr("Could not load this title: %1").arg(root.model.error)
        color: HaloTheme.palette.critical
    }

    // Once the main button has scrolled away, a bar takes over the top so
    // playing is never a scroll away.
    Rectangle {
        id: compactBar

        // True once the hero's main button has scrolled out of sight.
        readonly property bool shown:
            heroPlay.mapToItem(scroller.contentItem, 0, heroPlay.height).y < scroller.contentY

        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 60
        color: HaloTheme.palette.sheetSurface
        opacity: shown ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: 160 } }

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: HaloTheme.palette.cardStroke
        }

        Label {
            x: 64
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - 64 - playCompact.width - 40
            elide: Text.ElideRight
            text: root.title.name || ""
            font.family: HaloTheme.displayFamily
            font.pixelSize: 18
            font.weight: Font.Bold
        }

        Button {
            id: playCompact

            anchors.right: parent.right
            anchors.rightMargin: root.gutter
            anchors.verticalCenter: parent.verticalCenter
            kind: Button.Kind.Accent
            iconName: "play"
            text: root.model.playLabel
            onClicked: root.openSheet("")
        }
    }

    IconButton {
        x: 16
        y: 12
        controlSize: 36
        iconName: "back"
        Accessible.name: qsTr("Back")
        onClicked: root.navigator.pop()
    }
}
