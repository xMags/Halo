pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui
import "railMotion.js" as RailMotion

// The navigation rail: an 80 px strip with the six sections and, at the
// foot, the account. A section names itself under its icon while pointed
// at; the selected one sits on a halo that travels between rows.
//
// Pages open on top of a section, so the stack's root, not the screen in
// view, decides which row is lit: opening a poster from Home leaves Home
// lit, which is where Back goes.
//
// The pane is not a surface: it sits on the window's ground.
Item {
    id: root

    required property Navigator navigator
    /// Transfers running or queued: a dot on the Downloads icon while any are.
    property int activeTransfers: 0
    /// The rail's icons: 1.5 times the halo set's design size, 36 device
    /// pixels at 125% (3-pixel strokes), large enough to read at a glance.
    readonly property real iconSize: 28.8
    /// The account glyph inside its disc: the set's design size, 24 device
    /// pixels at 125%, where its 2-unit strokes cover whole pixels.
    readonly property real smallIconSize: 19.2
    /// Where the icons' centres sit across the rail's rows.
    readonly property real iconCentre: (HaloTheme.navWidth - 8) / 2
    property string accountName: ""
    /// The account's standing, such as `ADMIN`, shown after its name.
    property string accountRole: ""
    /// The account's own picture; empty for the stock avatar.
    property string accountPicture: ""

    readonly property var sections: [
        { section: "home", label: qsTr("Home"), glyph: "home" },
        { section: "search", label: qsTr("Search"), glyph: "search" },
        { section: "library", label: qsTr("Library"), glyph: "library" },
        { section: "history", label: qsTr("History"), glyph: "history" },
        { section: "downloads", label: qsTr("Downloads"), glyph: "downloads" },
        { section: "addons", label: qsTr("Add-ons"), glyph: "addons" },
        { section: "settings", label: qsTr("Settings"), glyph: "settings" }
    ]

    /// The section rows' spacing, centre to centre.
    readonly property real sectionPitch: 80
    /// The halo's diameter.
    readonly property real haloSize: 52
    /// The lit section's row, or -1 when no section is lit.
    readonly property int litIndex: root.sections.findIndex(entry => entry.section === root.navigator.section)
    /// How far the lit row's icon has risen for its caption; the lit row
    /// writes it.
    property real litLift: 0
    // The halo's edges in the column, animated apart from the lift.
    property real haloTop: 0
    property real haloBottom: 0
    // Where the halo stretches to before snapping onto the new row.
    property real haloSpanTop: 0
    property real haloSpanBottom: 0
    property bool haloPlaced: false

    /// The centre of section row `index` in the column.
    function haloCentre(index) {
        return column.topPadding + index * sectionPitch + sectionPitch / 2
    }

    /// Takes the halo to the lit row: placed at once the first time, slid
    /// there after, from wherever it is (a slide caught midway carries on).
    /// The new row's icon plays its motion as the halo sets off.
    function moveHalo() {
        haloSlide.stop()
        if (litIndex < 0) {
            haloPlaced = false
            return
        }
        const top = haloCentre(litIndex) - haloSize / 2
        const bottom = top + haloSize
        if (!haloPlaced) {
            haloTop = top
            haloBottom = bottom
            haloPlaced = true
            return
        }
        if (Math.abs(top - haloTop) < 0.5 && Math.abs(bottom - haloBottom) < 0.5)
            return
        haloSpanTop = Math.min(haloTop, top)
        haloSpanBottom = Math.max(haloBottom, bottom)
        haloSlide.start()
        root.haloDeparted(litIndex)
    }

    /// The halo has set off for section row `index`: its icon plays its motion.
    signal haloDeparted(int index)

    implicitWidth: HaloTheme.navWidth
    clip: true

    // One row of the rail: the subtle hover and press fills every row shares.
    component PaneRow: T.AbstractButton {
        id: row

        property bool lit: false
        /// Whether a lit row fills its box; the section rows mark the
        /// selected page with a halo behind the icon instead, and paint no
        /// hover or press box while lit.
        property bool boxed: true
        /// Shown as a tooltip.
        property string tip: ""
        /// The corners of the hover and press fill.
        property real boxRadius: 4

        hoverEnabled: true

        background: Rectangle {
            radius: row.boxRadius
            color: {
                const palette = HaloTheme.palette
                if (row.lit && row.boxed)
                    return row.down ? palette.chartDim : palette.navSelection
                // The halo already marks a lit section row; a hover box
                // around it would read as a second, square halo.
                if (row.lit)
                    return "transparent"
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

    /// Scrolls the lit row into view when the sections do not all fit.
    function revealLit() {
        if (litIndex < 0)
            return
        const top = haloCentre(litIndex) - sectionPitch / 2
        const bottom = top + sectionPitch
        if (top < sectionsView.contentY)
            sectionsView.contentY = top
        else if (bottom > sectionsView.contentY + sectionsView.height)
            sectionsView.contentY = Math.max(0, bottom - sectionsView.height)
    }

    onLitIndexChanged: {
        root.moveHalo()
        root.revealLit()
    }
    Component.onCompleted: root.moveHalo()

    // The sections scroll when the window is too short to show them all
    // above the account row; the halo scrolls with them.
    Flickable {
        id: sectionsView

        anchors.top: parent.top
        anchors.bottom: account.top
        anchors.bottomMargin: 4
        width: parent.width
        contentWidth: width
        contentHeight: column.y + column.height
        interactive: contentHeight > height
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        // The selected page's soft halo, behind its icon. There is one, and it
        // travels: on a change of page it stretches from the old row over the
        // new one, then lets go of the old, so it never jumps.
        Rectangle {
            x: column.x + root.iconCentre - width / 2
            y: column.y + root.haloTop - root.litLift
            width: root.haloSize
            height: root.haloBottom - root.haloTop
            radius: width / 2
            visible: root.litIndex >= 0
            color: HaloTheme.palette.accentTint
        }

        SequentialAnimation {
            id: haloSlide

            // Stretch: the edge on the new row's side runs ahead, accelerating.
            ParallelAnimation {
                NumberAnimation {
                    target: root
                    property: "haloTop"
                    to: root.haloSpanTop
                    duration: 110
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: [0.5, 0, 0.9, 0.5, 1, 1]
                }
                NumberAnimation {
                    target: root
                    property: "haloBottom"
                    to: root.haloSpanBottom
                    duration: 110
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: [0.5, 0, 0.9, 0.5, 1, 1]
                }
            }
            // Snap: the trailing edge catches up, decelerating onto the row.
            ParallelAnimation {
                NumberAnimation {
                    target: root
                    property: "haloTop"
                    to: root.haloCentre(root.litIndex) - root.haloSize / 2
                    duration: 170
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: [0.1, 0.6, 0.3, 1, 1, 1]
                }
                NumberAnimation {
                    target: root
                    property: "haloBottom"
                    to: root.haloCentre(root.litIndex) + root.haloSize / 2
                    duration: 170
                    easing.type: Easing.BezierSpline
                    easing.bezierCurve: [0.1, 0.6, 0.3, 1, 1, 1]
                }
            }
        }

        Column {
            id: column

            x: 4
            width: parent.width - 8
            topPadding: 8

            Repeater {
                model: root.sections

                Item {
                    id: slot

                    required property var modelData
                    required property int index

                    /// How far the icon has risen for its caption: the halo
                    /// rises with it on the selected page.
                    readonly property real lift: sectionRow.lift
                    /// Where the selection motion is, in ms; 0 at rest.
                    property real motionTime: 0

                    /// Plays the icon's selection motion from its start.
                    function playMotion() {
                        motion.stop()
                        motion.duration = RailMotion.duration(slot.modelData.section)
                        motion.to = motion.duration
                        motion.start()
                    }

                    // Generous gaps between the icons: rows 80 px apart.
                    width: column.width
                    height: root.sectionPitch

                    NumberAnimation {
                        id: motion

                        target: slot
                        property: "motionTime"
                        from: 0
                        // Linear: the tracks carry their own curves.
                        easing.type: Easing.Linear
                        onStopped: slot.motionTime = 0
                    }

                    Connections {
                        target: root

                        function onHaloDeparted(index: int) {
                            if (index === slot.index)
                                slot.playMotion()
                        }
                    }

                    // The halo rises with the lit row's icon.
                    Binding {
                        when: sectionRow.lit
                        target: root
                        property: "litLift"
                        value: slot.lift
                    }

                    PaneRow {
                        id: sectionRow

                        // A 72 px tile that also holds the caption, centred in
                        // its slot.
                        y: 4
                        width: parent.width
                        height: 72
                        boxRadius: 12
                        lit: root.navigator.section === slot.modelData.section
                        boxed: false
                        Accessible.name: slot.modelData.label
                        onClicked: root.navigator.setRoot(slot.modelData.section)

                        /// 0 to 1: how far the caption under the icon is shown,
                        /// naming the row the pointer is on.
                        property real reveal: hovered ? 1 : 0
                        /// How far the icon and its halo rise to make room for
                        /// the caption, so the pair sits centred in the tile.
                        readonly property real lift: 9 * reveal

                        Behavior on reveal {
                            NumberAnimation {
                                duration: 150
                                easing.type: Easing.OutCubic
                            }
                        }

                        // Muted until pointed at, so only the selected page,
                        // in the accent, stands out.
                        readonly property color ink: {
                            if (lit)
                                return HaloTheme.palette.accent
                            if (down)
                                return HaloTheme.palette.textSecondary
                            return hovered ? HaloTheme.palette.textPrimary : HaloTheme.palette.textTertiary
                        }

                        contentItem: Item {
                            Icon {
                                id: sectionIcon

                                // The selected page's icon is the same outline,
                                // in the accent, over the rail's halo.
                                x: root.iconCentre - width / 2
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.verticalCenterOffset: -sectionRow.lift
                                set: "halo"
                                name: slot.modelData.glyph
                                size: root.iconSize
                                color: sectionRow.ink

                                // The selection motion, about the icon's centre.
                                transform: [
                                    Scale {
                                        origin.x: sectionIcon.width / 2
                                        origin.y: sectionIcon.height / 2
                                        xScale: RailMotion.value(slot.modelData.section, "scaleX",
                                                                 slot.motionTime, 1)
                                        yScale: RailMotion.value(slot.modelData.section, "scaleY",
                                                                 slot.motionTime, 1)
                                    },
                                    Rotation {
                                        origin.x: sectionIcon.width / 2
                                        origin.y: sectionIcon.height / 2
                                        angle: RailMotion.value(slot.modelData.section, "rotation",
                                                                slot.motionTime, 0)
                                    },
                                    Translate {
                                        y: RailMotion.value(slot.modelData.section, "translateY",
                                                            slot.motionTime, 0) * root.iconSize / 24
                                    }
                                ]
                            }

                            // The caption under the icon, or under the halo on
                            // the selected page.
                            AppText {
                                x: root.iconCentre - width / 2
                                y: parent.height / 2 - sectionRow.lift + 3
                                   + (sectionRow.lit ? root.haloSize / 2 : sectionIcon.height / 2)
                                width: parent.width - 4
                                visible: sectionRow.reveal > 0
                                opacity: sectionRow.reveal
                                horizontalAlignment: Text.AlignHCenter
                                elide: Text.ElideRight
                                text: slot.modelData.label
                                textFormat: Text.PlainText
                                color: sectionRow.ink
                                font.family: HaloTheme.sansFamily
                                font.pixelSize: 12
                                PixelAlign.enabled: true
                                PixelAlign.baseline: true
                            }

                            // Something is downloading: a dot on the icon's
                            // upper right.
                            Rectangle {
                                x: sectionIcon.x + sectionIcon.width - width + 2
                                y: sectionIcon.y - 1
                                width: 10
                                height: 10
                                radius: 5
                                visible: slot.modelData.section === "downloads" && root.activeTransfers > 0
                                color: HaloTheme.palette.accent
                                border.width: 2
                                border.color: HaloTheme.palette.window
                            }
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
        height: 56
        boxRadius: 12
        // Its name and standing, else what it opens.
        tip: root.accountName.length === 0 ? qsTr("Server & account")
                                           : [root.accountName, root.accountRole]
                                             .filter(part => part.length > 0).join(" · ")
        Accessible.name: qsTr("Server & account")
        onClicked: root.navigator.setRoot("settings")

        contentItem: Item {
            Item {
                id: avatar

                // Under the icons.
                x: root.iconCentre - width / 2
                anchors.verticalCenter: parent.verticalCenter
                width: 40
                height: 40

                Rectangle {
                    anchors.fill: parent
                    radius: 20
                    visible: root.accountPicture.length === 0 || !picture.loaded
                    color: HaloTheme.palette.accentTint

                    Icon {
                        anchors.centerIn: parent
                        set: "halo"
                        name: "account"
                        size: root.smallIconSize
                        color: HaloTheme.palette.accent
                    }
                }

                ArtImage {
                    id: picture

                    anchors.fill: parent
                    radius: 20
                    visible: loaded
                    source: root.accountPicture
                    placeholder: "person"
                }
            }
        }
    }
}
