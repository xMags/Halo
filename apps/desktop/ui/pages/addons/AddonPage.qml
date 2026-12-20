import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// One add-on's own page, opened from its card: its logo large, its name and
// what it adds, the switch that shows its catalogs on Home, what it is for
// and which catalogs it has, what its developer says about it, and, for one
// of your own that is not built in, the card that uninstalls it.
//
// Its address is never shown: it often carries a key.
Item {
    id: root

    required property SettingsModel model
    required property Navigator navigator
    required property Breakpoints breakpoints
    required property AddonActions actions

    /// The add-on this page is about, found again in the list on each change
    /// (its switch, a new version), or null once it is gone.
    readonly property var entry: {
        const screen = root.navigator.screen
        if (screen.name !== "addon")
            return null
        return root.model.addons.find(addon => addon.id === screen.id && addon.global === screen.global)
               || null
    }
    readonly property bool own: entry !== null && !entry.global
    readonly property bool longAbout: entry !== null && entry.description.length > 220
    property bool aboutOpen: false

    readonly property real gutter: Math.max(breakpoints.gutter, (width - 768) / 2)
    readonly property real columnWidth: width - 2 * gutter

    // Uninstalled here or elsewhere: nothing left to show.
    onEntryChanged: {
        if (entry === null && visible && navigator.screen.name === "addon")
            navigator.pop()
    }
    onVisibleChanged: {
        aboutOpen = false
        scroller.contentY = -scroller.topMargin
    }

    SectionHeader {
        id: head

        width: parent.width
        title: qsTr("Add-ons")
        gutter: root.gutter
        // Above the list, which scrolls up under its glass.
        z: 1
        scrolled: scroller.contentY + scroller.topMargin
        backdrop: scroller
        showBack: true
        onBackRequested: root.navigator.pop()
    }

    SmoothWheel {
        flickable: scroller
    }

    Flickable {
        id: scroller

        // From the page's top: the content starts below the header and
        // passes under it.
        anchors.fill: parent
        topMargin: head.height
        contentWidth: width
        contentHeight: page.height + 64
        boundsBehavior: Flickable.StopAtBounds
        T.ScrollBar.vertical: ScrollBar {
            topPadding: head.height + 3
        }
        clip: true

        Column {
            id: page

            x: root.gutter
            y: 12
            width: root.columnWidth
            spacing: 24
            visible: root.entry !== null

            // The add-on, large.
            Item {
                width: parent.width
                height: Math.max(heroLogo.height, heroText.implicitHeight)

                AddonLogo {
                    id: heroLogo

                    width: 132
                    height: 132
                    radius: 28
                    source: root.entry ? root.entry.logo : ""
                }

                Column {
                    id: heroText

                    anchors.left: heroLogo.right
                    anchors.leftMargin: 28
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 10

                    Column {
                        width: parent.width
                        spacing: 4

                        Label {
                            width: parent.width
                            text: root.entry ? root.entry.name : ""
                            font.family: HaloTheme.displayFamily
                            font.pixelSize: 32
                            font.weight: Font.DemiBold
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }

                        Label {
                            width: parent.width
                            visible: text.length > 0
                            text: {
                                const entry = root.entry
                                if (!entry)
                                    return ""
                                return [entry.version.length > 0 ? qsTr("Version %1").arg(entry.version) : "",
                                        entry.builtIn ? qsTr("Built in") : "",
                                        entry.global ? qsTr("Set up on the server for everyone") : "",
                                        entry.shadowed ? qsTr("Not in use: also installed for everyone") : ""]
                                       .filter(part => part.length > 0).join(" · ")
                            }
                            font.pixelSize: 13
                            color: HaloTheme.palette.textSecondary
                            wrapMode: Text.Wrap
                        }
                    }

                    AddonKinds {
                        width: parent.width
                        visible: root.entry !== null && root.entry.kinds.length > 0
                        kinds: root.entry ? root.entry.kinds : []
                    }

                    Button {
                        visible: root.own && root.entry.configurable
                        iconName: "settings"
                        text: qsTr("Configure")
                        onClicked: root.actions.configure(root.entry, "", "")
                    }
                }
            }

            // On or off, Home, and what it is for.
            Rectangle {
                width: parent.width
                height: facts.y + facts.height
                visible: useRow.visible || homeRow.visible || facts.rows.length > 0
                radius: 14
                color: HaloTheme.palette.cardFill
                border.width: PixelAlign.grid.pixels(1)
                border.color: HaloTheme.palette.cardStroke
                PixelAlign.enabled: true

                // For this viewer only, on any add-on but the two Halo needs.
                Item {
                    id: useRow

                    width: parent.width
                    height: visible ? 68 : 0
                    visible: root.entry !== null && root.entry.canTurnOff

                    Column {
                        anchors.left: parent.left
                        anchors.leftMargin: 22
                        anchors.right: useToggle.left
                        anchors.rightMargin: 16
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2

                        Label {
                            text: qsTr("Use this add-on")
                            font.pixelSize: 14
                            font.weight: Font.Medium
                        }

                        Label {
                            width: parent.width
                            text: root.entry !== null && root.entry.turnedOff
                                  ? qsTr("Off: Halo does not use it for you.")
                                  : qsTr("Turn it off to stop its rows, sources and subtitles, for you only.")
                            font.pixelSize: 12
                            color: HaloTheme.palette.textSecondary
                            elide: Text.ElideRight
                        }
                    }

                    Toggle {
                        id: useToggle

                        anchors.right: parent.right
                        anchors.rightMargin: 22
                        anchors.verticalCenter: parent.verticalCenter
                        checked: root.entry !== null && !root.entry.turnedOff
                        Accessible.name: qsTr("Use this add-on")
                        onToggled: root.model.setAddonOn(root.entry.id, checked)
                    }

                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: PixelAlign.hairline
                        visible: homeRow.visible || facts.rows.length > 0
                        color: HaloTheme.palette.divider
                        PixelAlign.enabled: true
                    }
                }

                Item {
                    id: homeRow

                    y: useRow.height
                    width: parent.width
                    height: visible ? 68 : 0
                    visible: root.entry !== null && root.entry.hasCatalogs && !root.entry.turnedOff

                    Column {
                        anchors.left: parent.left
                        anchors.leftMargin: 22
                        anchors.right: homeToggle.left
                        anchors.rightMargin: 16
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2

                        Label {
                            text: qsTr("Show on Home")
                            font.pixelSize: 14
                            font.weight: Font.Medium
                        }

                        Label {
                            width: parent.width
                            text: root.entry !== null && !root.entry.homeSwitchable
                                  ? qsTr("The server keeps it off Home for everyone.")
                                  : root.own ? qsTr("Its catalogs appear as rows on Home.")
                                             : qsTr("Only on your Home: it stays installed for everyone.")
                            font.pixelSize: 12
                            color: HaloTheme.palette.textSecondary
                            elide: Text.ElideRight
                        }
                    }

                    Toggle {
                        id: homeToggle

                        anchors.right: parent.right
                        anchors.rightMargin: 22
                        anchors.verticalCenter: parent.verticalCenter
                        checked: root.entry !== null && !root.entry.hidden
                        enabled: root.entry !== null && root.entry.homeSwitchable
                        Accessible.name: qsTr("Show on Home")
                        onToggled: root.model.setCatalogsHidden(root.entry.id, !checked, root.entry.global)
                    }

                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: PixelAlign.hairline
                        visible: facts.rows.length > 0
                        color: HaloTheme.palette.divider
                        PixelAlign.enabled: true
                    }
                }

                AddonFacts {
                    id: facts

                    y: useRow.height + homeRow.height
                    width: parent.width
                    border.width: 0
                    horizontalPadding: 22
                    verticalPadding: 14
                    fontSize: 13
                    rows: root.entry ? [
                        { label: qsTr("For"), value: root.entry.forLine },
                        { label: qsTr("Catalogs"), value: root.entry.catalogNames.join(", ") }
                    ].filter(row => row.value.length > 0) : []
                }
            }

            // In its developer's words, which can be anything: kept apart,
            // and folded when long.
            Rectangle {
                width: parent.width
                height: about.implicitHeight + 36
                visible: root.entry !== null && root.entry.description.trim().length > 0
                radius: 14
                color: HaloTheme.palette.mutedFill

                Column {
                    id: about

                    x: 22
                    y: 18
                    width: parent.width - 44
                    spacing: 8

                    Kicker {
                        text: qsTr("From its developer")
                    }

                    Label {
                        width: parent.width
                        text: root.entry ? root.entry.description.trim() : ""
                        textFormat: Text.PlainText
                        font.pixelSize: 13
                        lineHeight: 20
                        lineHeightMode: Text.FixedHeight
                        color: HaloTheme.palette.textSecondary
                        wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                        maximumLineCount: root.longAbout && !root.aboutOpen ? 3 : 1000
                        elide: Text.ElideRight
                    }

                    LinkButton {
                        visible: root.longAbout
                        text: root.aboutOpen ? qsTr("Show less") : qsTr("Show more")
                        onClicked: root.aboutOpen = !root.aboutOpen
                    }
                }
            }

            // Uninstalling: destructive, so on its own card, in red.
            Rectangle {
                width: parent.width
                height: 76
                visible: root.own && !root.entry.builtIn
                radius: 14
                color: HaloTheme.palette.cardFill
                border.width: PixelAlign.grid.pixels(1)
                border.color: HaloTheme.palette.criticalStroke
                PixelAlign.enabled: true

                Rectangle {
                    id: trashTile

                    x: 22
                    anchors.verticalCenter: parent.verticalCenter
                    width: 40
                    height: 40
                    radius: 10
                    color: HaloTheme.palette.criticalTint

                    Icon {
                        anchors.centerIn: parent
                        name: "delete"
                        size: 18
                        color: HaloTheme.palette.critical
                    }
                }

                Column {
                    anchors.left: trashTile.right
                    anchors.leftMargin: 18
                    anchors.right: uninstallButton.left
                    anchors.rightMargin: 18
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2

                    Label {
                        width: parent.width
                        text: root.entry ? qsTr("Uninstall %1").arg(root.entry.name) : ""
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }

                    Label {
                        width: parent.width
                        text: qsTr("Halo stops using it. To bring it back you need its address again.")
                        font.pixelSize: 12
                        color: HaloTheme.palette.textSecondary
                        elide: Text.ElideRight
                    }
                }

                Button {
                    id: uninstallButton

                    anchors.right: parent.right
                    anchors.rightMargin: 22
                    anchors.verticalCenter: parent.verticalCenter
                    kind: Button.Kind.DangerFill
                    text: qsTr("Uninstall")
                    onClicked: root.actions.uninstall(root.entry, () => root.navigator.pop())
                }
            }
        }
    }
}
