pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// What the add-ons offer for the video the main button plays, per quality,
// with each quality's share of the sources (`.watch` in detail.css). The
// same request the source picker makes, so opening it afterwards is instant.
Glass {
    id: root

    required property DetailPalette colors
    required property SourcesModel availability
    signal browse()

    readonly property var groups: availability.availability.groups || []
    readonly property int total: availability.availability.total || 0
    readonly property int subtitleLanguages: availability.availability.subtitleLanguages || 0
    readonly property var meter: availability.allowance.meter
    readonly property int most: Math.max(1, ...groups.map(g => g.count))

    implicitWidth: 340
    implicitHeight: column.implicitHeight + 42
    fill: colors.glassFill
    edge: colors.glassEdge
    shine: colors.glassShine
    shadowColor: colors.glassShadow

    Column {
        id: column

        x: 22
        y: 20
        width: parent.width - 44

        AppText {
            bottomPadding: 4
            text: qsTr("Ways to watch")
            color: root.colors.ink72
            font.family: HaloTheme.sansFamily
            font.pixelSize: 13
            font.weight: Font.DemiBold
            textFormat: Text.PlainText
        }

        // How many plays the account has left, on a server that counts them.
        Row {
            objectName: "playsLeft"
            visible: root.meter.text !== undefined && !root.availability.blocked
            topPadding: 8
            bottomPadding: 4
            spacing: 14

            PlayMeterBars {
                anchors.verticalCenter: parent.verticalCenter
                anchors.verticalCenterOffset: 2
                meter: root.meter
                litColor: root.colors.ink
                spentColor: root.colors.barTrack
            }

            AppText {
                anchors.verticalCenter: parent.verticalCenter
                anchors.verticalCenterOffset: 2
                text: root.meter.text || ""
                color: root.meter.tone === "low" ? HaloTheme.palette.caution : root.colors.ink
                font.family: HaloTheme.sansFamily
                font.pixelSize: 14
                textFormat: Text.PlainText
            }
        }

        // Nothing here plays now: the server's words stand where the
        // sources would, and there is nothing to browse.
        Column {
            id: held

            objectName: "playsUsed"
            visible: root.availability.blocked
            width: parent.width
            topPadding: 10

            PlayMeterBars {
                bottomPadding: 18
                meter: root.meter
                barWidth: (held.width - spacing * (count - 1)) / count
                spentColor: root.colors.barTrack

                readonly property int count: Math.max(1, root.meter.segments || 0)
            }

            AppText {
                width: parent.width
                wrapMode: Text.WordWrap
                text: root.availability.notice.title || ""
                color: root.colors.ink
                font.family: HaloTheme.sansFamily
                font.pixelSize: 19
                font.weight: Font.DemiBold
                textFormat: Text.PlainText
            }

            AppText {
                width: parent.width
                topPadding: 6
                wrapMode: Text.WordWrap
                text: root.availability.notice.text || ""
                color: root.colors.ink72
                font.family: HaloTheme.sansFamily
                font.pixelSize: 14
                textFormat: Text.PlainText
            }
        }

        Row {
            visible: root.availability.loading
            topPadding: 12
            spacing: 8

            Spinner {
                anchors.verticalCenter: parent.verticalCenter
                size: 14
            }

            AppText {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Asking your add-ons…")
                color: root.colors.ink55
                font.family: HaloTheme.sansFamily
                font.pixelSize: 13
                textFormat: Text.PlainText
            }
        }

        Repeater {
            model: root.groups

            T.AbstractButton {
                id: row

                required property var modelData
                required property int index

                // Reaches 10 px past the column on each side, as the CSS row does.
                x: -10
                width: column.width + 20
                height: 40
                topInset: 4
                onClicked: root.browse()

                background: Rectangle {
                    y: 4
                    height: 36
                    radius: 10
                    color: row.hovered ? root.colors.hover : "transparent"

                    Behavior on color {
                        ColorAnimation { duration: 120 }
                    }
                }

                contentItem: Item {
                    QualityMedal {
                        x: 10
                        y: 4 + (36 - height) / 2
                        size: QualityMedal.Size.Small
                        plate: row.modelData.plate
                        tag: row.modelData.tag
                        finish: row.modelData.finish
                    }

                    // The share of sources, growing in once the panel is up.
                    Rectangle {
                        id: track

                        x: 10 + 82 + 12
                        y: 4 + 16
                        width: row.width - x - 12 - 74 - 12 - 12 - 10
                        height: 4
                        radius: 2
                        color: root.colors.meterTrack
                        clip: true

                        Rectangle {
                            id: share

                            width: track.width * Math.max(0.04, row.modelData.count / root.most)
                            height: parent.height
                            radius: 2
                            color: root.colors.meter
                            gradient: row.modelData.gold ? goldRamp : null
                            transformOrigin: Item.Left
                            scale: 0

                            Gradient {
                                id: goldRamp

                                orientation: Gradient.Horizontal
                                GradientStop { position: 0; color: root.colors.goldLo }
                                GradientStop { position: 1; color: root.colors.goldHi }
                            }

                            Component.onCompleted: grow.start()

                            SequentialAnimation {
                                id: grow

                                PauseAnimation { duration: 300 }
                                NumberAnimation {
                                    target: share
                                    property: "scale"
                                    to: 1
                                    duration: 900
                                    easing.type: Easing.BezierSpline
                                    easing.bezierCurve: [0.2, 0.8, 0.2, 1, 1, 1]
                                }
                            }
                        }
                    }

                    AppText {
                        x: track.x + track.width + 12
                        width: 74
                        y: 4 + (36 - height) / 2
                        horizontalAlignment: Text.AlignRight
                        text: row.modelData.count === 1 ? qsTr("1 source") : qsTr("%1 sources").arg(row.modelData.count)
                        color: root.colors.ink72
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 13
                        font.features: { "tnum": 1 }
                        textFormat: Text.PlainText
                        PixelAlign.enabled: true
                        PixelAlign.baseline: true
                    }

                    // A chevron slides in on hover.
                    Icon {
                        x: row.width - 10 - 12 - (row.hovered ? 0 : 4)
                        y: 4 + (36 - height) / 2
                        name: "chevronRight"
                        size: 12
                        color: root.colors.ink50
                        opacity: row.hovered ? 1 : 0

                        Behavior on opacity {
                            NumberAnimation { duration: 150 }
                        }
                        Behavior on x {
                            NumberAnimation { duration: 150 }
                        }
                    }
                }
            }
        }

        AppText {
            visible: !root.availability.loading && !root.availability.blocked && root.total === 0
                     && root.availability.failedAddons === 0
            topPadding: 12
            width: parent.width
            wrapMode: Text.WordWrap
            text: qsTr("No add-on offers streams for this title.")
            color: root.colors.ink55
            font.family: HaloTheme.sansFamily
            font.pixelSize: 13
            textFormat: Text.PlainText
        }

        // The request itself failed: no add-on was asked at all, so there is
        // no name to blame and no "nothing offered" to claim.
        AppText {
            visible: !root.availability.loading && root.total === 0 && root.availability.failedAddons > 0
                     && root.availability.failedNames.length === 0
            topPadding: 12
            width: parent.width
            wrapMode: Text.WordWrap
            text: qsTr("Could not reach your add-ons. Check your connection and try again.")
            color: HaloTheme.palette.critical
            font.family: HaloTheme.sansFamily
            font.pixelSize: 13
            textFormat: Text.PlainText
        }

        Repeater {
            model: root.availability.failedNames

            AppText {
                required property string modelData

                topPadding: 12
                width: column.width
                wrapMode: Text.WordWrap
                text: qsTr("%1 did not answer.").arg(modelData)
                color: HaloTheme.palette.critical
                font.family: HaloTheme.sansFamily
                font.pixelSize: 13
                textFormat: Text.PlainText
            }
        }

        Item {
            visible: root.subtitleLanguages > 0
            width: parent.width
            height: visible ? 14 + 1 + 14 + subtitles.implicitHeight : 0

            Rectangle {
                y: 14
                width: parent.width
                height: PixelAlign.hairline
                PixelAlign.enabled: true
                color: root.colors.glassLine
            }

            AppText {
                id: subtitles

                y: 29
                text: qsTr("Subtitles")
                color: root.colors.ink72
                font.family: HaloTheme.sansFamily
                font.pixelSize: 13
                textFormat: Text.PlainText
            }

            AppText {
                y: 29
                anchors.right: parent.right
                text: root.subtitleLanguages === 1 ? qsTr("1 language") : qsTr("%1 languages").arg(root.subtitleLanguages)
                color: root.colors.ink72
                font.family: HaloTheme.sansFamily
                font.pixelSize: 13
                textFormat: Text.PlainText
            }
        }

        Item {
            visible: browseButton.visible
            width: 1
            height: 16
        }

        T.AbstractButton {
            id: browseButton

            visible: !root.availability.blocked
            width: parent.width
            height: 40
            focusPolicy: Qt.TabFocus
            text: qsTr("Browse all sources")
            onClicked: root.browse()
            scale: down ? 0.98 : 1

            Behavior on scale {
                NumberAnimation { duration: 120 }
            }

            background: Rectangle {
                radius: 10
                color: browseButton.hovered ? root.colors.browseHover : root.colors.browse
                border.width: PixelAlign.grid.pixels(1)
                PixelAlign.enabled: true
                border.color: root.colors.glassEdge

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -5
                    radius: 15
                    visible: browseButton.visualFocus
                    color: "transparent"
                    border.width: PixelAlign.grid.pixels(2)
                    PixelAlign.enabled: true
                    border.color: root.colors.focus
                }
            }

            contentItem: AppText {
                text: browseButton.text
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                color: root.colors.ink
                font.family: HaloTheme.sansFamily
                font.pixelSize: 14
                font.weight: Font.Medium
                textFormat: Text.PlainText
                PixelAlign.enabled: true
                PixelAlign.baseline: true
            }
        }
    }
}
