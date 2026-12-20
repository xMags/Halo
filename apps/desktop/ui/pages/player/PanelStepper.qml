import QtQuick
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// A delay in the Playback panel: its name and note, then a − / value / +
// stepper in a hairline frame. Tapping the value puts it back to zero.
PanelCard {
    id: root

    property string title: ""
    property string note: ""
    /// In seconds.
    property real value: 0
    /// One step, in seconds.
    property real step: 0.05
    /// The furthest either way, in seconds.
    property real limit: 5

    /// Asks for `seconds` as the new value, already kept within the limit.
    signal changeRequested(real seconds)

    function request(seconds) {
        // Whole steps only: repeated float additions would drift.
        const steps = Math.round(seconds / root.step)
        const limitSteps = Math.round(root.limit / root.step)
        root.changeRequested(Math.max(-limitSteps, Math.min(limitSteps, steps)) * root.step)
    }

    component StepButton: T.AbstractButton {
        id: stepButton

        property string glyph: ""

        width: 32
        height: 30
        hoverEnabled: true
        focusPolicy: Qt.TabFocus

        background: Rectangle {
            color: Qt.rgba(1, 1, 1, stepButton.hovered ? 0.14 : 0.06)

            FocusRing {
                controlRadius: 0
                visible: stepButton.visualFocus
            }
        }

        contentItem: AppText {
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: stepButton.glyph
            textFormat: Text.PlainText
            color: "#ffffff"
            font.family: HaloTheme.sansFamily
            font.pixelSize: 16
            PixelAlign.enabled: true
            PixelAlign.baseline: true
        }
    }

    Item {
        width: parent.width
        height: Math.max(labels.implicitHeight, 30)

        Column {
            id: labels

            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - stepper.width - 12
            spacing: 3

            AppText {
                width: parent.width
                elide: Text.ElideRight
                text: root.title
                textFormat: Text.PlainText
                color: "#ffffff"
                font.family: HaloTheme.sansFamily
                font.pixelSize: 16
                font.weight: Font.DemiBold
            }

            AppText {
                width: parent.width
                wrapMode: Text.Wrap
                text: root.note
                textFormat: Text.PlainText
                color: Qt.rgba(1, 1, 1, 0.5)
                font.family: HaloTheme.sansFamily
                font.pixelSize: 13
            }
        }

        Rectangle {
            id: stepper

            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: 32 + 66 + 32 + 2
            height: 30 + 2
            radius: 6
            color: "transparent"
            border.width: PixelAlign.grid.pixels(1)
            PixelAlign.enabled: true
            border.color: Qt.rgba(1, 1, 1, 0.12)
            clip: true

            Row {
                x: 1
                y: 1

                StepButton {
                    glyph: "−"
                    Accessible.name: qsTr("Minus %1 ms").arg(Math.round(root.step * 1000))
                    onClicked: root.request(root.value - root.step)
                }

                T.AbstractButton {
                    id: reset

                    width: 66
                    height: 30
                    hoverEnabled: true
                    focusPolicy: Qt.TabFocus
                    Accessible.name: qsTr("Reset")
                    onClicked: root.changeRequested(0)

                    background: Rectangle {
                        color: reset.hovered ? Qt.rgba(1, 1, 1, 0.06) : "transparent"

                        FocusRing {
                            controlRadius: 0
                            visible: reset.visualFocus
                        }
                    }

                    contentItem: AppText {
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        text: (root.value > 0 ? "+" : "") + root.value.toFixed(2) + " s"
                        textFormat: Text.PlainText
                        color: "#ffffff"
                        font.family: HaloTheme.monoFamily
                        font.pixelSize: 13
                        font.features: { "tnum": 1 }
                        PixelAlign.enabled: true
                        PixelAlign.baseline: true
                    }
                }

                StepButton {
                    glyph: "+"
                    Accessible.name: qsTr("Plus %1 ms").arg(Math.round(root.step * 1000))
                    onClicked: root.request(root.value + root.step)
                }
            }
        }
    }
}
