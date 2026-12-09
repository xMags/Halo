import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// One of the state chips above the seek bar: a mono kicker over what is set
// now. It opens its part of the Playback panel, and is lit while that part
// is open.
T.AbstractButton {
    id: control

    property string kicker: ""
    property string value: ""
    property bool on: false
    /// The video, which the chip's glass frosts; none for a plain chip.
    property Item backdrop: null

    readonly property color accent: "#60cdff"

    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    Accessible.name: control.kicker + " " + control.value
    leftPadding: 13
    rightPadding: 13
    topPadding: 7
    bottomPadding: 7
    implicitWidth: Math.max(kickerText.implicitWidth, Math.min(210, valueText.implicitWidth))
                   + leftPadding + rightPadding
    // The value line keeps its height when empty, so every chip stands as tall.
    implicitHeight: kickerText.implicitHeight + 4 + 18 + topPadding + bottomPadding

    background: Item {
        // Frosted video under the chip's state colour; lit, the accent
        // shows untinted.
        Glass {
            anchors.fill: parent
            radius: 6
            backdrop: control.backdrop
            shadow: false
            blurRadius: 20
            ground: "black"
            fill: Qt.rgba(20 / 255, 20 / 255, 22 / 255, 0.55)
            edge: "transparent"
            shine: Qt.rgba(1, 1, 1, 0.06)
            tinted: !control.on
        }

        Rectangle {
            anchors.fill: parent
            radius: 6
            color: {
                if (control.on)
                    return Qt.rgba(96 / 255, 205 / 255, 1, 0.18)
                return control.hovered ? Qt.rgba(1, 1, 1, 0.08) : "transparent"
            }
            border.width: PixelAlign.grid.pixels(1)
            PixelAlign.enabled: true
            border.color: control.on ? Qt.rgba(96 / 255, 205 / 255, 1, 0.6) : Qt.rgba(1, 1, 1, 0.12)

            Behavior on color {
                ColorAnimation {
                    duration: 120
                }
            }
        }

        FocusRing {
            controlRadius: 6
            visible: control.visualFocus
        }
    }

    contentItem: Column {
        spacing: 4

        AppText {
            id: kickerText

            text: control.kicker
            textFormat: Text.PlainText
            color: control.on ? control.accent : Qt.rgba(1, 1, 1, 0.6)
            font.family: HaloTheme.monoFamily
            font.pixelSize: 12
            font.weight: Font.Bold
            font.letterSpacing: 1.92
        }

        AppText {
            id: valueText

            width: Math.min(210, implicitWidth)
            height: 18
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            text: control.value
            textFormat: Text.PlainText
            color: "#ffffff"
            font.family: HaloTheme.sansFamily
            font.pixelSize: 14
        }
    }
}
