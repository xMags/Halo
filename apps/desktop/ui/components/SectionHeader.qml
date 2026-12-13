import QtQuick
import Halo.App
import Halo.Ui

// The header every page except the title page opens with, the same on each,
// so moving between pages moves nothing: the page title at the gutter, then,
// for a page that has them, a row of tabs (`tabs`, the chosen one underlined)
// with the page's own controls at its right. A page without tabs keeps its
// controls on the title's row. A page reached from another page sets
// `showBack`.
//
// A page with tabs scrolls its title away: it passes how far its content has
// scrolled (`scrolled`), the title rides up with it, and the tab row stops at
// the top and stays there, on a strip of tinted glass that frosts the content
// passing under it. Such a page starts its scrolling view at its top, with
// this header's full height of empty room at the top of its content, puts
// this header above the view, so the two move together, and names the view
// as the glass's `backdrop`.
//
// A page without tabs can do the same: its whole header stays, and the glass
// comes in under it as the content scrolls beneath.
Item {
    id: root

    required property string title
    /// The page's side gutter (`Breakpoints.gutter`).
    property real gutter: 24
    property bool showBack: false
    /// The tabs' labels, counts included (`All (3)`); none for no tab row.
    property list<string> tabs: []
    property int currentTab: 0
    default property alias controls: right.data

    readonly property bool hasTabs: tabs.length > 0
    /// How far the page's content has scrolled from its top.
    property real scrolled: 0
    /// The scrolling view under the pinned header, which its glass frosts.
    property Item backdrop: null
    /// How far the title rides up before the tab row stops: the tab row
    /// then sits 12 from the top. None without tabs.
    readonly property real collapseRange: hasTabs ? 24 + 36 + 6 - 12 : 0
    readonly property real collapsed: Math.max(0, Math.min(scrolled, collapseRange))
    /// The header's height once its title has gone.
    readonly property real pinnedHeight: implicitHeight - collapseRange
    /// Room the tabs leave for the controls beside them.
    readonly property real controlsWidth: width - 2 * gutter - (hasTabs ? tabBar.implicitWidth + 16 : 0)

    signal backRequested()
    signal tabActivated(int index)

    implicitHeight: 24 + 36 + (hasTabs ? 6 + 36 : 0) + 12
    // Nothing of the title shows above the page.
    clip: collapsed > 0

    // The pinned header's glass: in as the content reaches it.
    Item {
        id: strip

        width: root.width
        height: root.pinnedHeight
        visible: root.backdrop !== null && opacity > 0
        opacity: Math.max(0, Math.min(1, root.hasTabs ? (root.scrolled - root.collapseRange + 8) / 24
                                                      : root.scrolled / 24))

        Glass {
            anchors.fill: parent
            backdrop: root.backdrop
            radius: 0
            shadow: false
            blurRadius: 24
            // The page's own colour, its two layers over the window: the
            // grid's gaps are see-through, and the posters under them must
            // not show through unfrosted.
            ground: Qt.tint(Qt.tint(HaloTheme.palette.window, HaloTheme.palette.navContentLayer),
                            HaloTheme.palette.contentLayer)
            fill: Qt.alpha(HaloTheme.palette.contentLayer, HaloTheme.dark ? 0.62 : 0.68)
            edge: "transparent"
            shine: "transparent"
            tinted: true
            tintStrength: HaloTheme.dark ? 0.45 : 0.3
            tintBrightness: HaloTheme.dark ? 0.3 : 1
        }

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: PixelAlign.hairline
            PixelAlign.enabled: true
            color: HaloTheme.palette.cardStroke
        }
    }

    Item {
        id: titleRow

        x: root.gutter
        y: 24 - root.collapsed
        // Gone by the time the tab row stops.
        opacity: root.collapseRange > 0 ? 1 - root.collapsed / root.collapseRange : 1
        width: root.width - 2 * root.gutter
        height: 36

        Button {
            id: back

            anchors.verticalCenter: parent.verticalCenter
            visible: root.showBack
            width: 34
            controlHeight: 34
            horizontalPadding: 0
            iconName: "back"
            Accessible.name: qsTr("Back")
            onClicked: root.backRequested()
        }

        Label {
            id: titleLabel

            x: root.showBack ? 34 + 14 : 0
            // Short of the controls when they share this row.
            width: parent.width - x - (root.hasTabs || right.width === 0 ? 0 : right.width + 16)
            height: parent.height
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            text: root.title
            font.family: HaloTheme.displayFamily
            font.pixelSize: 28
            font.weight: Font.DemiBold
            font.letterSpacing: -0.3
        }
    }

    Item {
        id: tabRow

        x: root.gutter
        y: 24 + 36 + 6 - root.collapsed
        width: root.width - 2 * root.gutter
        height: 36
        visible: root.hasTabs

        SelectorBar {
            id: tabBar

            anchors.verticalCenter: parent.verticalCenter
            labels: root.tabs
            currentIndex: root.currentTab
            onActivated: index => root.tabActivated(index)
        }
    }

    // The page's controls: beside the tabs, else on the title's row.
    Row {
        id: right

        anchors.right: parent.right
        anchors.rightMargin: root.gutter
        anchors.verticalCenter: root.hasTabs ? tabRow.verticalCenter : titleRow.verticalCenter
        spacing: 8
    }
}
