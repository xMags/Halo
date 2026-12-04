import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A track in the Playback panel: a selection dot, the track's name with a
// note under it, and a mono badge at the right (its codec, or how an add-on
// subtitle was matched). `expandable` adds a chevron beside the row that
// lists an add-on subtitle's other variants.
Item {
    id: root

    property string title: ""
    property string note: ""
    property string badge: ""
    /// The badge in green: a subtitle matched by the file's hash.
    property bool badgeGood: false
    property bool active: false
    /// Indented under the row it belongs to (a variant).
    property bool indent: false
    property bool expandable: false
    property bool expanded: false

    signal clicked()
    signal expandToggled()

    implicitHeight: row.implicitHeight + 3

    T.AbstractButton {
        id: row

        width: parent.width - (root.expandable ? 26 + 4 : 0)
        hoverEnabled: true
        focusPolicy: Qt.TabFocus
        Accessible.name: root.title
        Accessible.checkable: true
        Accessible.checked: root.active
        leftPadding: root.indent ? 28 : 12
        rightPadding: 12
        topPadding: 10
        bottomPadding: 10
        implicitHeight: Math.max(title.implicitHeight + (note.visible ? 2 + note.implicitHeight : 0), 18)
                        + topPadding + bottomPadding
        onClicked: root.clicked()

        background: Rectangle {
            radius: 6
            color: root.active ? Qt.rgba(1, 1, 1, 0.08)
                               : (row.hovered ? Qt.rgba(1, 1, 1, 0.05) : "transparent")

            FocusRing {
                controlRadius: 6
                visible: row.visualFocus
            }
        }

        contentItem: Item {
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 8
                height: 8
                radius: 4
                color: root.active ? "#60cdff" : "transparent"
            }

            Column {
                x: 8 + 11
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - x - (badge.visible ? badge.implicitWidth + 11 : 0)
                spacing: 2

                AppText {
                    id: title

                    width: parent.width
                    elide: Text.ElideRight
                    text: root.title
                    textFormat: Text.PlainText
                    color: root.active ? "#ffffff" : Qt.rgba(1, 1, 1, 0.86)
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 15
                    font.weight: root.active ? Font.DemiBold : Font.Normal
                }

                AppText {
                    id: note

                    width: parent.width
                    visible: root.note.length > 0
                    elide: Text.ElideRight
                    text: root.note
                    textFormat: Text.PlainText
                    color: Qt.rgba(1, 1, 1, 0.5)
                    font.family: HaloTheme.sansFamily
                    font.pixelSize: 13
                }
            }

            AppText {
                id: badge

                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                visible: root.badge.length > 0
                text: root.badge
                textFormat: Text.PlainText
                color: root.badgeGood ? "#6ccb5f" : Qt.rgba(1, 1, 1, 0.55)
                font.family: HaloTheme.monoFamily
                font.pixelSize: 12
                font.weight: Font.Bold
            }
        }
    }

    T.AbstractButton {
        id: more

        anchors.right: parent.right
        anchors.verticalCenter: row.verticalCenter
        visible: root.expandable
        width: 26
        height: 26
        hoverEnabled: true
        focusPolicy: Qt.TabFocus
        Accessible.name: qsTr("Show every variant")
        onClicked: root.expandToggled()

        background: Rectangle {
            radius: 4
            color: more.hovered ? Qt.rgba(1, 1, 1, 0.1) : "transparent"

            FocusRing {
                controlRadius: 4
                visible: more.visualFocus
            }
        }

        contentItem: Item {
            Icon {
                anchors.centerIn: parent
                set: "player"
                name: root.expanded ? "chevronUp" : "chevronDown"
                size: 12
                color: "#ffffff"
            }
        }

        ToolTip {
            visible: more.hovered
            text: more.Accessible.name
        }
    }
}
