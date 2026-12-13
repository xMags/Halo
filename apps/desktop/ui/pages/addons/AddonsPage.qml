pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// Add-ons: a line on how many are installed and how many show on Home, then
// two groups of cards, your own and the server's for everyone. Each card
// opens the add-on's page. The header finds an add-on by its name or by what
// it adds, and opens the dialog that adds one.
//
// The server's add-ons are managed on the server: only an admin switches
// their catalogs, and none is uninstalled here. Your own copy of an add-on
// the server also installs for everyone is greyed: the server uses its copy.
Item {
    id: root

    required property SettingsModel model
    required property Navigator navigator
    required property Breakpoints breakpoints
    required property AddonActions actions
    required property AddAddonDialog addDialog

    readonly property real gutter: Math.max(breakpoints.gutter, (width - 1028) / 2)
    readonly property real columnWidth: width - 2 * gutter
    readonly property int columns: columnWidth >= 720 ? 2 : 1
    readonly property string query: search.text.trim().toLowerCase()
    readonly property var shown: root.model.addons.filter(entry => root.matches(entry))
    readonly property int onHome: root.model.addons.filter(entry => entry.hasCatalogs && !entry.hidden).length

    function matches(entry) {
        if (root.query.length === 0)
            return true
        if (entry.name.toLowerCase().indexOf(root.query) >= 0)
            return true
        return entry.kinds.some(kind => kindWords.labelOf(kind).toLowerCase().indexOf(root.query) >= 0)
    }

    function open(entry) {
        root.navigator.push({ name: "addon", id: entry.id, global: entry.global })
    }

    // Only for the chips' names, which the search also finds.
    AddonKinds {
        id: kindWords

        visible: false
    }

    // One group of add-ons: its name, how many, a hairline to the edge, then
    // its cards in one or two columns.
    component AddonGroup: Column {
        id: group

        property string title
        property var entries: []

        width: parent.width
        spacing: 14
        visible: entries.length > 0

        Item {
            width: parent.width
            height: 22

            Label {
                id: groupTitle

                anchors.verticalCenter: parent.verticalCenter
                text: group.title
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }

            Label {
                id: groupCount

                anchors.left: groupTitle.right
                anchors.leftMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                text: group.entries.length
                font.family: HaloTheme.monoFamily
                font.pixelSize: 11
                color: HaloTheme.palette.textTertiary
            }

            Rectangle {
                anchors.left: groupCount.right
                anchors.leftMargin: 12
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                height: PixelAlign.hairline
                color: HaloTheme.palette.divider
                PixelAlign.enabled: true
            }
        }

        Grid {
            id: cards

            width: parent.width
            columns: root.columns
            columnSpacing: 16
            rowSpacing: 16

            Repeater {
                model: group.entries

                delegate: AddonCard {
                    id: card

                    required property var modelData

                    width: (cards.width - (root.columns - 1) * cards.columnSpacing) / root.columns
                    entry: card.modelData
                    admin: root.model.isAdmin
                    onClicked: root.open(card.modelData)
                    onConfigureRequested: root.actions.configure(card.modelData, "", "")
                    onUninstallRequested: root.actions.uninstall(card.modelData, null)
                    onHomeToggled: shown => root.model.setCatalogsHidden(card.modelData.id, !shown,
                                                                         card.modelData.global)
                }
            }
        }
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

        SearchBox {
            id: search

            width: Math.min(240, Math.max(140, root.columnWidth - 420))
            placeholderText: qsTr("Find an add-on")
        }

        Button {
            kind: Button.Kind.Accent
            iconName: "add"
            text: qsTr("Add add-on")
            onClicked: root.addDialog.show()
        }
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
            // Room for a card's lift and its shadow under the pointer.
            y: 4
            width: root.columnWidth
            spacing: 32

            Label {
                text: qsTr("%n installed", "", root.model.addons.length) + " · "
                      + qsTr("%n showing on Home", "", root.onHome)
                font.pixelSize: 14
                color: HaloTheme.palette.textSecondary
            }

            AddonGroup {
                title: qsTr("Yours")
                entries: root.shown.filter(entry => !entry.global)
            }

            AddonGroup {
                title: qsTr("For everyone")
                entries: root.shown.filter(entry => entry.global)
            }

            Label {
                width: parent.width
                visible: root.shown.length === 0 && root.query.length > 0
                topPadding: 40
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("No add-on matches “%1”.").arg(search.text.trim())
                font.pixelSize: 14
                color: HaloTheme.palette.textSecondary
            }
        }
    }
}
