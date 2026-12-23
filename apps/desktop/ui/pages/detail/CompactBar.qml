import QtQuick
import Halo.App
import Halo.Ui

// The glass bar that takes over the top once the main button scrolls out of
// sight, so playback is never a scroll away (`.compact-bar`): the logo or
// name, the time left and a small main button, sliding down as it appears.
Item {
    id: root

    required property DetailPalette colors
    required property DetailModel model
    /// When the title can play again; empty when it can now.
    property string waitLabel: ""
    required property real gutter
    /// The page under the bar, which it frosts.
    property Item backdrop: null
    property bool shown: false
    /// How the logo is drawn, as on the hero (HeroLogoJudge).
    property string logoTreatment: "original"
    readonly property bool logoDrawn: logo.drawn

    signal openSources()

    height: 64
    clip: false

    Item {
        id: bar

        width: parent.width
        height: parent.height
        y: root.shown ? 0 : -height
        opacity: root.shown ? 1 : 0
        visible: opacity > 0
        enabled: root.shown

        Behavior on y {
            NumberAnimation {
                duration: 300
                easing.type: Easing.BezierSpline
                easing.bezierCurve: [0.2, 0.8, 0.2, 1, 1, 1]
            }
        }
        Behavior on opacity {
            NumberAnimation { duration: 300 }
        }

        Glass {
            anchors.fill: parent
            radius: 0
            backdrop: root.backdrop
            tracking: bar.y
            blurRadius: 24
            fill: root.colors.compactFill
            edge: "transparent"
            shine: "transparent"
            shadow: false
        }

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: PixelAlign.hairline
            PixelAlign.enabled: true
            color: root.colors.glassEdge
        }

        TitleLogo {
            id: logo

            x: root.gutter + 38 + 16
            anchors.verticalCenter: parent.verticalCenter
            visible: root.logoDrawn
            source: root.model.title.logo || ""
            treatment: root.logoTreatment
            maxWidth: 220
            maxHeight: 28
            ink: root.colors.ink
            darkGround: !root.colors.light
        }

        AppText {
            x: root.gutter + 38 + 16
            anchors.verticalCenter: parent.verticalCenter
            width: timeLeft.x - x - 16
            visible: !root.logoDrawn && root.logoTreatment !== "pending"
            elide: Text.ElideRight
            text: root.model.title.name || ""
            color: root.colors.ink
            font.family: HaloTheme.sansFamily
            font.pixelSize: 16
            font.weight: Font.DemiBold
            textFormat: Text.PlainText
        }

        AppText {
            id: timeLeft

            anchors.right: play.left
            anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            text: root.model.playTimeLeft
            color: root.colors.ink55
            font.family: HaloTheme.sansFamily
            font.pixelSize: 13
            textFormat: Text.PlainText
        }

        PlaySlab {
            id: play

            anchors.right: parent.right
            anchors.rightMargin: root.gutter
            anchors.verticalCenter: parent.verticalCenter
            small: true
            colors: root.colors
            text: root.model.playLabel
            waitLabel: root.waitLabel
            focusPolicy: root.shown ? Qt.TabFocus : Qt.NoFocus
            onClicked: root.openSources()
        }
    }
}
