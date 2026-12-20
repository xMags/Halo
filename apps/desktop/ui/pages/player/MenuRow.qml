import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A choice in one of the player's menus: a check where it is the one in
// use, its name with a note under it, and at the right a mono badge (a
// track's codec), a plain word (a speed's description), or a chevron that
// lists what the row gathers (a language's versions). Right and Left open
// and close that list.
T.AbstractButton {
    id: root

    property string title: ""
    property string note: ""
    property string badge: ""
    /// The badge in green: a subtitle matched to this very file.
    property bool badgeGood: false
    /// A plain word at the right, in the note's colour.
    property string trailing: ""
    /// This is the choice in use.
    property bool active: false
    /// Under the row it belongs to (one version of a language).
    property bool indent: false
    property bool expandable: false
    property bool expanded: false
    /// Keeps the chevron's room even without one, so a list that mixes rows
    /// with and without versions keeps its badges in one column.
    property bool reserveChevron: false

    signal expandToggled()

    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    Accessible.name: root.note.length > 0 ? root.title + ", " + root.note : root.title
    Accessible.checkable: true
    Accessible.checked: root.active
    leftPadding: root.indent ? 30 : 10
    // The chevron brings its own margin: a row that keeps its space keeps
    // the same padding, so badges line up whether a row has one or not.
    rightPadding: root.expandable || root.reserveChevron ? 4 : 10
    topPadding: 7
    bottomPadding: 7
    implicitHeight: Math.max(40, label.implicitHeight + (noteLine.visible ? 1 + noteLine.implicitHeight : 0)
                                 + topPadding + bottomPadding)

    Keys.onRightPressed: event => {
        event.accepted = root.expandable && !root.expanded
        if (event.accepted)
            root.expandToggled()
    }
    Keys.onLeftPressed: event => {
        event.accepted = root.expandable && root.expanded
        if (event.accepted)
            root.expandToggled()
    }

    background: Rectangle {
        radius: 8
        color: root.down ? Qt.rgba(1, 1, 1, 0.12) : (root.hovered ? Qt.rgba(1, 1, 1, 0.07) : "transparent")

        FocusRing {
            controlRadius: 8
            visible: root.visualFocus
        }
    }

    contentItem: Item {
        implicitHeight: label.implicitHeight + (noteLine.visible ? 1 + noteLine.implicitHeight : 0)

        Icon {
            anchors.verticalCenter: parent.verticalCenter
            visible: root.active
            set: "player"
            name: "check"
            size: 14
            color: "#60cdff"
        }

        Column {
            x: 26
            anchors.verticalCenter: parent.verticalCenter
            width: end.x - x - 8
            spacing: 1

            AppText {
                id: label

                width: parent.width
                elide: Text.ElideRight
                text: root.title
                textFormat: Text.PlainText
                color: "#ffffff"
                font.family: HaloTheme.sansFamily
                font.pixelSize: 14
                font.weight: root.active ? Font.DemiBold : Font.Normal
            }

            AppText {
                id: noteLine

                width: parent.width
                visible: root.note.length > 0
                elide: Text.ElideRight
                text: root.note
                textFormat: Text.PlainText
                color: Qt.rgba(1, 1, 1, 0.55)
                font.family: HaloTheme.sansFamily
                font.pixelSize: 12
            }
        }

        Row {
            id: end

            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6

            AppText {
                anchors.verticalCenter: parent.verticalCenter
                visible: root.badge.length > 0
                text: root.badge
                textFormat: Text.PlainText
                color: root.badgeGood ? "#7fe0a8" : Qt.rgba(1, 1, 1, 0.5)
                font.family: HaloTheme.monoFamily
                font.pixelSize: 11
                font.weight: Font.Bold
                font.letterSpacing: 0.88
            }

            AppText {
                anchors.verticalCenter: parent.verticalCenter
                visible: root.trailing.length > 0
                text: root.trailing
                textFormat: Text.PlainText
                color: Qt.rgba(1, 1, 1, 0.55)
                font.family: HaloTheme.sansFamily
                font.pixelSize: 12
            }

            Item {
                anchors.verticalCenter: parent.verticalCenter
                visible: root.reserveChevron && !root.expandable
                width: 30
                height: 30
            }

            // Its own button: the row picks, the chevron only opens.
            T.AbstractButton {
                id: chevron

                anchors.verticalCenter: parent.verticalCenter
                visible: root.expandable
                width: 30
                height: 30
                hoverEnabled: true
                focusPolicy: Qt.NoFocus
                Accessible.name: root.expanded ? qsTr("Hide versions") : qsTr("Show versions")
                onClicked: root.expandToggled()

                background: Rectangle {
                    radius: 6
                    color: chevron.hovered ? Qt.rgba(1, 1, 1, 0.1) : "transparent"
                }

                contentItem: Item {
                    Icon {
                        anchors.centerIn: parent
                        set: "player"
                        name: root.expanded ? "chevronUp" : "chevronDown"
                        size: 12
                        color: Qt.rgba(1, 1, 1, 0.8)
                    }
                }
            }
        }
    }
}
