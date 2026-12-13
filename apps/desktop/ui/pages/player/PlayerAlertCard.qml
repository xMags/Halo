pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Halo.App
import Halo.Ui

// A card over the video that says why nothing plays (`.player-error-card`):
// a warning glyph, a title and a line, and the ways on at the right.
Rectangle {
    id: root

    property string title: ""
    property string text: ""
    /// Offers Try again (a status clip that may change; not a hard failure).
    property bool canRetry: false
    /// Offers Choose another source (false when there is no sheet to go back to).
    property bool canChooseAnother: true

    signal retryRequested()
    signal chooseAnotherRequested()

    width: Math.min(parent.width - 80, 560)
    height: row.implicitHeight + 40
    radius: 10
    color: Qt.rgba(20 / 255, 20 / 255, 24 / 255, 0.86)
    border.width: PixelAlign.grid.pixels(1)
    PixelAlign.enabled: true
    border.color: Qt.rgba(1, 1, 1, 0.14)

    RowLayout {
        id: row

        anchors.fill: parent
        anchors.leftMargin: 24
        anchors.rightMargin: 24
        anchors.topMargin: 20
        anchors.bottomMargin: 20
        spacing: 16

        Icon {
            Layout.alignment: Qt.AlignVCenter
            name: "warning"
            size: 22
            color: "#ffffff"
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            spacing: 4

            AppText {
                Layout.fillWidth: true
                text: root.title
                color: "#ffffff"
                font.family: HaloTheme.sansFamily
                font.pixelSize: 16
                font.weight: Font.DemiBold
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }

            AppText {
                Layout.fillWidth: true
                text: root.text
                color: Qt.rgba(1, 1, 1, 0.6)
                font.family: HaloTheme.sansFamily
                font.pixelSize: 14
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
            }
        }

        // The buttons keep their own width; the words wrap instead.
        ColumnLayout {
            Layout.alignment: Qt.AlignVCenter
            Layout.minimumWidth: implicitWidth
            spacing: 8
            visible: root.canRetry || root.canChooseAnother

            Button {
                objectName: "alertRetry"
                Layout.fillWidth: true
                visible: root.canRetry
                controlHeight: 36
                text: qsTr("Try again")
                onClicked: root.retryRequested()
            }

            Button {
                objectName: "alertChooseAnother"
                Layout.fillWidth: true
                visible: root.canChooseAnother
                controlHeight: 36
                kind: Button.Kind.Accent
                text: qsTr("Choose another source")
                onClicked: root.chooseAnotherRequested()
            }
        }
    }
}
