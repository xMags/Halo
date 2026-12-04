import QtQuick
import Halo.App
import Halo.Ui

// The header every page except the title page opens with, the same on each,
// so moving between pages moves nothing: the page title at the gutter, then,
// for a page that has them, a row of tabs (`tabs`, the chosen one underlined)
// with the page's own controls at its right. A page without tabs keeps its
// controls on the title's row. A page reached from another page sets
// `showBack`.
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
    /// Room the tabs leave for the controls beside them.
    readonly property real controlsWidth: width - 2 * gutter - (hasTabs ? tabBar.implicitWidth + 16 : 0)

    signal backRequested()
    signal tabActivated(int index)

    implicitHeight: 24 + 36 + (hasTabs ? 6 + 36 : 0) + 12

    Item {
        id: titleRow

        x: root.gutter
        y: 24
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
        y: titleRow.y + titleRow.height + 6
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
