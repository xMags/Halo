pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The navigation pane: a toggle, the six sections under a MENU header, up
// to three shortcuts back into whatever is half-watched, and the account at
// the foot. Open it is 224 px; closed, a 56 px strip of icons where each
// row names itself in a tooltip and the shortcuts are gone.
//
// Pages open on top of a section, so the stack's root, not the screen in
// view, decides which row is lit: opening a poster from Home leaves Home
// lit, which is where Back goes.
//
// The pane is not a surface: it sits on the window's ground.
Item {
    id: root

    required property Navigator navigator
    property bool open: true
    /// Transfers running or queued: the count on the Downloads row.
    property int activeTransfers: 0
    /// The rail's icons: the halo set's design size, 24 device pixels at
    /// 125%, where its 2-unit strokes cover whole pixels.
    readonly property real iconSize: 19.2
    /// The shortcuts: `{ title, meta, poster }`, at most three are shown.
    property var jumpItems: []
    property string accountName: ""
    /// The mono line under the name, such as `ADMIN`.
    property string accountRole: ""
    /// The account's own picture; empty for the stock avatar.
    property string accountPicture: ""

    signal toggleRequested()
    signal jumpActivated(int index)
    /// A right click or the menu key on a shortcut; `x`, `y` in the window.
    signal jumpMenuRequested(int index, real x, real y, bool keyboard)

    readonly property var sections: [
        { section: "home", label: qsTr("Home"), glyph: "home" },
        { section: "search", label: qsTr("Search"), glyph: "search" },
        { section: "library", label: qsTr("Library"), glyph: "library" },
        { section: "history", label: qsTr("History"), glyph: "history" },
        { section: "downloads", label: qsTr("Downloads"), glyph: "downloads" },
        { section: "settings", label: qsTr("Settings"), glyph: "settings" }
    ]
    readonly property int jumpLimit: 3

    implicitWidth: open ? HaloTheme.navWidth : HaloTheme.navCompactWidth
    clip: true

    Behavior on implicitWidth {
        NumberAnimation {
            duration: 200
            easing.type: Easing.OutExpo
        }
    }

    // One row of the pane: the subtle hover and press fills every row shares.
    component PaneRow: T.AbstractButton {
        id: row

        property bool lit: false
        /// Shown as a tooltip while the pane is closed.
        property string tip: ""

        hoverEnabled: true

        background: Rectangle {
            radius: 4
            color: {
                const palette = HaloTheme.palette
                if (row.lit)
                    return row.down ? palette.chartDim : palette.navSelection
                if (row.down)
                    return palette.subtlePressed
                return row.hovered ? palette.subtleHover : "transparent"
            }

            Behavior on color {
                ColorAnimation {
                    duration: 83
                }
            }

            FocusRing {
                anchors.margins: -1
                controlRadius: 1
                visible: row.visualFocus
            }
        }

        ToolTip {
            visible: row.hovered && row.tip.length > 0
            text: row.tip
        }
    }

    Column {
        id: column

        x: 4
        width: parent.width - 8

        // The toggle sits 4 px further in while closed, over the icons.
        PaneRow {
            x: root.open ? 0 : 4
            width: 40
            // A 36 px button with 6 px above and 2 below, as the pane toggle is.
            height: 44
            topInset: 6
            bottomInset: 2
            topPadding: 6
            bottomPadding: 2
            tip: root.open ? qsTr("Close Navigation") : qsTr("Open Navigation")
            Accessible.name: tip
            onClicked: root.toggleRequested()

            contentItem: Item {
                Icon {
                    anchors.centerIn: parent
                    anchors.verticalCenterOffset: 2
                    set: "halo"
                    name: "menu"
                    size: root.iconSize
                }
            }
        }

        AppText {
            width: parent.width
            height: 32
            leftPadding: 8
            topPadding: 6
            text: qsTr("MENU")
            textFormat: Text.PlainText
            elide: Text.ElideRight
            color: HaloTheme.palette.textTertiary
            font.family: HaloTheme.monoFamily
            font.pixelSize: 12
            font.bold: true
        }

        Repeater {
            model: root.sections

            Item {
                id: slot

                required property var modelData

                width: column.width
                height: 40

                PaneRow {
                    id: sectionRow

                    y: 2
                    width: parent.width
                    height: 36
                    lit: root.navigator.section === slot.modelData.section
                    tip: root.open ? "" : slot.modelData.label
                    Accessible.name: slot.modelData.label
                    onClicked: root.navigator.setRoot(slot.modelData.section)

                    readonly property color ink: {
                        if (lit)
                            return HaloTheme.palette.accent
                        return down ? HaloTheme.palette.textSecondary
                                    : HaloTheme.palette.textPrimary
                    }

                    contentItem: Item {
                        Icon {
                            // Centred 20 px in while open, 24 while closed,
                            // which centres it in the strip; the selected
                            // page's icon is the filled one.
                            x: (root.open ? 20 : 24) - width / 2
                            anchors.verticalCenter: parent.verticalCenter
                            set: "halo"
                            name: slot.modelData.glyph + (sectionRow.lit ? "Active" : "")
                            size: root.iconSize
                            color: sectionRow.ink
                        }

                        Label {
                            x: 44
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - 44 - 12 - (badge.visible ? badge.width + 8 : 0)
                            visible: root.open
                            elide: Text.ElideRight
                            text: slot.modelData.label
                            font.pixelSize: 14
                            color: sectionRow.ink
                        }

                        Rectangle {
                            id: badge

                            anchors.right: parent.right
                            anchors.rightMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            visible: root.open && slot.modelData.section === "downloads"
                                     && root.activeTransfers > 0
                            width: Math.max(16, badgeText.implicitWidth + 8)
                            height: 16
                            radius: 8
                            color: HaloTheme.palette.accent

                            AppText {
                                id: badgeText

                                anchors.centerIn: parent
                                text: root.activeTransfers
                                textFormat: Text.PlainText
                                color: HaloTheme.palette.onAccent
                                font.family: HaloTheme.sansFamily
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                            }
                        }
                    }
                }
            }
        }

        AppText {
            width: parent.width
            height: 44
            leftPadding: 8
            topPadding: 18
            visible: jumpRows.count > 0
            text: qsTr("JUMP BACK IN")
            textFormat: Text.PlainText
            elide: Text.ElideRight
            color: HaloTheme.palette.textTertiary
            font.family: HaloTheme.monoFamily
            font.pixelSize: 12
            font.bold: true
        }

        Repeater {
            id: jumpRows

            // Only while the pane is open.
            model: root.open ? root.jumpItems.slice(0, root.jumpLimit) : []

            Item {
                id: jumpSlot

                required property var modelData
                required property int index

                width: column.width
                height: 44

                PaneRow {
                    id: jumpRow

                    y: 2
                    width: parent.width
                    height: 40
                    tip: jumpSlot.modelData.title
                    Accessible.name: jumpSlot.modelData.title
                    onClicked: root.jumpActivated(jumpSlot.index)

                    Keys.onMenuPressed: {
                        const point = jumpRow.mapToItem(null, 0, jumpRow.height)
                        root.jumpMenuRequested(jumpSlot.index, point.x, point.y, true)
                    }

                    TapHandler {
                        acceptedButtons: Qt.RightButton
                        onTapped: eventPoint => {
                            const point = jumpRow.mapToItem(null, eventPoint.position.x,
                                                            eventPoint.position.y)
                            root.jumpMenuRequested(jumpSlot.index, point.x, point.y, false)
                        }
                    }

                    contentItem: Item {
                        ArtImage {
                            x: 12
                            anchors.verticalCenter: parent.verticalCenter
                            width: 24
                            height: 34
                            radius: 4
                            source: jumpSlot.modelData.poster ?? ""
                        }

                        Label {
                            x: 46
                            y: 2
                            width: parent.width - 46 - 24
                            height: 20
                            elide: Text.ElideRight
                            text: jumpSlot.modelData.title
                            color: jumpRow.down ? HaloTheme.palette.textSecondary
                                                : HaloTheme.palette.textPrimary
                        }

                        MonoLabel {
                            x: 46
                            y: 22
                            width: parent.width - 46 - 24
                            height: 16
                            elide: Text.ElideRight
                            text: jumpSlot.modelData.meta
                        }
                    }
                }
            }
        }
    }

    // The account, at the foot: it opens Settings.
    PaneRow {
        id: account

        x: 4
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 8
        width: parent.width - 8
        height: 44
        tip: root.open || root.accountName.length === 0 ? qsTr("Server & account")
                                                         : root.accountName
        Accessible.name: qsTr("Server & account")
        onClicked: root.navigator.setRoot("settings")

        contentItem: Item {
            Item {
                id: avatar

                // 4 px in while open; centred in the strip while closed.
                x: root.open ? 4 : (parent.width - width) / 2
                anchors.verticalCenter: parent.verticalCenter
                width: 28
                height: 28

                Rectangle {
                    anchors.fill: parent
                    radius: 14
                    visible: root.accountPicture.length === 0 || !picture.loaded
                    color: HaloTheme.palette.accentTint

                    Icon {
                        anchors.centerIn: parent
                        set: "halo"
                        name: "account"
                        size: root.iconSize
                        color: HaloTheme.palette.accent
                    }
                }

                ArtImage {
                    id: picture

                    anchors.fill: parent
                    radius: 14
                    visible: loaded
                    source: root.accountPicture
                    placeholder: "person"
                }
            }

            Label {
                x: 42
                y: 1
                width: parent.width - 42 - 4
                height: 21
                visible: root.open
                elide: Text.ElideRight
                text: root.accountName
                font.pixelSize: 16
                font.weight: Font.DemiBold
                color: account.down ? HaloTheme.palette.textSecondary
                                    : HaloTheme.palette.textPrimary
            }

            AppText {
                x: 42
                y: 24
                width: parent.width - 42 - 4
                height: 16
                visible: root.open
                elide: Text.ElideRight
                text: root.accountRole
                textFormat: Text.PlainText
                color: HaloTheme.palette.accent
                font.family: HaloTheme.monoFamily
                font.pixelSize: 12
                font.bold: true
                font.letterSpacing: 1.44
            }
        }
    }
}
