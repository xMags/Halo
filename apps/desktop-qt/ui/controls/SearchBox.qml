import QtQuick
import Halo.App
import Halo.Ui

// The search field: a text box with a query glyph at its right edge and,
// while it holds text, a clear button beside that.
FocusScope {
    id: root

    property alias text: input.text
    property string placeholderText: qsTr("Search movies and series")
    /// The 480 x 36 box of the Search page instead of the 300 x 32 one.
    property bool large: false
    readonly property alias inputItem: input

    /// Enter was pressed in the field.
    signal accepted()

    implicitWidth: large ? 480 : 300
    implicitHeight: large ? 36 : 32

    HoverHandler {
        id: hover
    }

    Surface {
        anchors.fill: parent
        fill: input.activeFocus ? HaloTheme.palette.textFieldActiveFill
                                : (hover.hovered ? HaloTheme.palette.controlHover
                                                 : HaloTheme.palette.controlFill)
        stroke: HaloTheme.palette.controlStroke
    }

    // The bottom edge: the lowest slice of a second, stronger outline, so it
    // follows the rounded corners.
    Item {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: input.activeFocus ? 2 : 1
        clip: true

        Rectangle {
            width: parent.width
            height: root.height
            anchors.bottom: parent.bottom
            radius: 4
            color: "transparent"
            border.width: PixelAlign.grid.pixels(input.activeFocus ? 2 : 1)
            PixelAlign.enabled: true
            border.color: input.activeFocus ? HaloTheme.palette.accentFill
                                            : HaloTheme.palette.controlStrongStroke
        }
    }

    TextInput {
        id: input

        anchors.left: parent.left
        anchors.leftMargin: 11
        anchors.right: buttons.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        verticalAlignment: TextInput.AlignVCenter
        focus: true
        clip: true
        selectByMouse: true
        color: HaloTheme.palette.textPrimary
        selectionColor: HaloTheme.palette.accentFill
        selectedTextColor: HaloTheme.palette.onAccent
        font.family: HaloTheme.sansFamily
        font.pixelSize: root.large ? 16 : 15
        onAccepted: root.accepted()

        Label {
            anchors.fill: parent
            verticalAlignment: Text.AlignVCenter
            visible: input.text.length === 0 && input.preeditText.length === 0
            text: root.placeholderText
            font: input.font
            elide: Text.ElideRight
            color: input.activeFocus ? HaloTheme.palette.placeholderTextFocused
                                     : HaloTheme.palette.placeholderText
        }
    }

    Row {
        id: buttons

        anchors.right: parent.right
        anchors.rightMargin: 3
        anchors.verticalCenter: parent.verticalCenter
        spacing: 5

        Rectangle {
            width: 32
            height: 24
            radius: 4
            visible: input.text.length > 0
            color: clearHover.hovered ? HaloTheme.palette.subtleHover : "transparent"

            Icon {
                anchors.centerIn: parent
                name: "close"
                size: 12
                color: HaloTheme.palette.textSecondary
            }

            HoverHandler {
                id: clearHover
            }

            TapHandler {
                onTapped: {
                    input.clear()
                    input.forceActiveFocus()
                }
            }
        }

        Item {
            width: 32
            height: 24

            Icon {
                anchors.centerIn: parent
                name: "search"
                size: 12
            }
        }
    }
}
