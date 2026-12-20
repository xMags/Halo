import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// The title page's round glass button (`.glass-round`): a frosted circle with
// a faint edge, lighter on hover, pressed a little smaller. `on` fills it
// with the page's ink (in the library). A tip below names it after a short
// hover, as `.dh-tip` does.
T.AbstractButton {
    id: root

    required property DetailPalette colors
    required property string iconName
    property real controlSize: 46
    property real iconSize: 18
    property bool on: false
    /// The words of the tip under the button; none when empty.
    property string tip: ""
    /// What the glass frosts, and what moves it over that (see Glass).
    property Item backdrop: null
    property var tracking: null

    implicitWidth: controlSize
    implicitHeight: controlSize
    focusPolicy: Qt.TabFocus
    Accessible.name: root.tip

    scale: root.down ? 0.96 : 1
    Behavior on scale {
        NumberAnimation { duration: 120 }
    }

    background: Item {
        Glass {
            anchors.fill: parent
            radius: width / 2
            backdrop: root.backdrop
            tracking: root.tracking
            blurRadius: 12
            saturate: 1
            shadow: false
            shine: "transparent"
            edge: root.colors.glassEdge
            fill: root.on ? (root.hovered ? root.colors.roundOnHover : root.colors.roundOn)
                          : (root.hovered ? root.colors.roundHover : root.colors.round)

            Behavior on fill {
                ColorAnimation { duration: 120 }
            }
        }

        Rectangle {
            anchors.fill: parent
            anchors.margins: -5
            radius: width / 2
            visible: root.visualFocus
            color: "transparent"
            border.width: PixelAlign.grid.pixels(2)
            PixelAlign.enabled: true
            border.color: root.colors.focus
        }
    }

    contentItem: Item {
        Icon {
            anchors.centerIn: parent
            name: root.iconName
            size: root.iconSize
            color: root.on ? root.colors.inkInverse : root.colors.ink
        }
    }

    // The tip: in after a quarter second of hover, rising 4 px.
    Rectangle {
        id: tipBox

        readonly property bool wanted: root.tip.length > 0 && (root.hovered || root.visualFocus)

        x: (root.width - width) / 2
        y: root.height + 10 + (wanted ? 0 : -4)
        z: 10
        width: tipText.implicitWidth + 20
        height: tipText.implicitHeight + 12
        radius: 8
        color: root.colors.tipFill
        border.width: PixelAlign.grid.pixels(1)
        PixelAlign.enabled: true
        border.color: root.colors.glassEdge
        opacity: wanted ? 1 : 0
        visible: opacity > 0

        Behavior on opacity {
            SequentialAnimation {
                PauseAnimation { duration: tipBox.wanted ? 250 : 0 }
                NumberAnimation { duration: 150 }
            }
        }
        Behavior on y {
            SequentialAnimation {
                PauseAnimation { duration: tipBox.wanted ? 250 : 0 }
                NumberAnimation { duration: 150 }
            }
        }

        AppText {
            id: tipText

            anchors.centerIn: parent
            text: root.tip
            color: root.colors.ink
            font.family: HaloTheme.sansFamily
            font.pixelSize: 12
            textFormat: Text.PlainText
            PixelAlign.enabled: true
            PixelAlign.baseline: true
        }
    }
}
