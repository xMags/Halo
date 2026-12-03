pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import Halo.App
import Halo.Ui

// The carousel at the top of Home: up to five titles, a backdrop under a
// scrim, the title, its facts and the actions. It moves on every six seconds
// and rests while the pointer is over it.
Item {
    id: root

    required property var titles
    required property real gutter
    required property real heroHeight
    required property real titleSize

    readonly property int dwell: 6000
    property int index: 0
    readonly property var current: titles.length > 0 ? titles[Math.min(index, titles.length - 1)] : null

    signal detailsRequested(var title)

    implicitHeight: heroHeight
    height: heroHeight
    onTitlesChanged: index = 0

    Repeater {
        model: root.titles

        ArtImage {
            required property var modelData
            required property int index

            anchors.fill: parent
            radius: 0
            source: modelData.background || modelData.poster || ""
            opacity: index === root.index ? 1 : 0

            Behavior on opacity {
                NumberAnimation {
                    duration: 600
                }
            }
        }
    }

    // The picture fades out at the bottom into the page.
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop {
                position: 0
                color: HaloTheme.palette.heroScrimSoft
            }
            GradientStop {
                position: 0.55
                color: HaloTheme.palette.heroScrimSoft
            }
            GradientStop {
                position: 1
                color: HaloTheme.palette.window
            }
        }
    }

    Column {
        // Over the art, which is dark in both themes.
        HaloTheme.scheme: HaloTheme.Dark
        visible: root.current !== null
        anchors.left: parent.left
        anchors.leftMargin: root.gutter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 36
        width: Math.min(parent.width - root.gutter * 2, 560)
        spacing: 10

        Kicker {
            text: qsTr("FEATURED")
        }

        Label {
            width: parent.width
            text: root.current ? root.current.name : ""
            elide: Text.ElideRight
            font.family: HaloTheme.displayFamily
            font.pixelSize: root.titleSize
            font.weight: Font.ExtraBold
        }

        Label {
            visible: text.length > 0
            text: root.current ? [root.current.imdbRating ? "★ " + root.current.imdbRating : "",
                                  root.current.releaseInfo || ""].filter(t => t.length > 0).join("  ·  ")
                               : ""
            font.pixelSize: 13
            color: HaloTheme.palette.textSecondary
        }

        Label {
            width: parent.width
            visible: text.length > 0
            text: root.current ? root.current.description || "" : ""
            maximumLineCount: 3
            wrapMode: Text.Wrap
            elide: Text.ElideRight
            font.pixelSize: 14
            color: HaloTheme.palette.textSecondary
        }

        Row {
            spacing: 10

            Button {
                kind: Button.Kind.Accent
                controlHeight: 36
                iconName: "play"
                text: root.current && root.current.type === "series" ? qsTr("Choose episode") : qsTr("Play")
                onClicked: root.detailsRequested(root.current)
            }

            Button {
                controlHeight: 36
                text: qsTr("Details")
                onClicked: root.detailsRequested(root.current)
            }
        }
    }

    // The pips; the active one fills over a dwell and then moves on.
    Row {
        visible: root.titles.length > 1
        anchors.right: parent.right
        anchors.rightMargin: root.gutter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 36
        spacing: 6

        Repeater {
            model: root.titles.length

            Rectangle {
                id: pip

                required property int index
                readonly property bool active: index === root.index

                width: active ? 32 : 10
                height: 4
                radius: 2
                color: HaloTheme.palette.controlStrongStroke

                Behavior on width {
                    NumberAnimation {
                        duration: 200
                    }
                }

                Rectangle {
                    visible: pip.active
                    width: parent.width * fill.progress
                    height: parent.height
                    radius: 2
                    color: HaloTheme.palette.accent
                }

                QtObject {
                    id: fill

                    property real progress: 0
                }

                NumberAnimation {
                    target: fill
                    property: "progress"
                    from: 0
                    to: 1
                    duration: root.dwell
                    running: pip.active && !hover.hovered && root.titles.length > 1
                    onFinished: root.index = (root.index + 1) % root.titles.length
                }

                TapHandler {
                    onTapped: root.index = pip.index
                }
            }
        }
    }

    HoverHandler {
        id: hover
    }
}
