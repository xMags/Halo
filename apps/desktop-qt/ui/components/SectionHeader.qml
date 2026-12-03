import QtQuick
import Halo.App
import Halo.Ui

// The header every page except the title page opens with: the page title,
// bottom-aligned against whatever controls the page owns, which go in as
// children. A page reached from another page sets `showBack`.
Item {
    id: root

    required property string title
    /// The page's side gutter (`Breakpoints.gutter`).
    property real gutter: 24
    property bool showBack: false
    default property alias controls: right.data

    signal backRequested()

    implicitHeight: Math.max(36, right.implicitHeight) + 24

    Button {
        id: back

        x: root.gutter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 14
        visible: root.showBack
        width: 34
        controlHeight: 34
        horizontalPadding: 0
        iconName: "back"
        Accessible.name: qsTr("Back")
        onClicked: root.backRequested()
    }

    Label {
        anchors.left: parent.left
        anchors.leftMargin: root.gutter + (root.showBack ? 34 + 14 : 0)
        anchors.right: right.left
        anchors.rightMargin: 16
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 12
        height: 36
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        text: root.title
        font.family: HaloTheme.displayFamily
        font.pixelSize: 30
        font.weight: Font.DemiBold
        font.letterSpacing: -0.3
    }

    Row {
        id: right

        anchors.right: parent.right
        anchors.rightMargin: root.gutter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 12
        spacing: 16
    }
}
