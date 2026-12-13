import QtQuick
import Halo.App
import Halo.Ui

// What the app shows once someone is signed in, until the pages built by the
// later stages replace it: who is signed in, to which server, and a way out.
Item {
    id: root

    required property AppSession session

    Column {
        anchors.centerIn: parent
        spacing: 14

        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Signed in as %1").arg(root.session.accountName)
            font.family: HaloTheme.displayFamily
            font.pixelSize: 30
            font.weight: Font.DemiBold
        }

        MonoLabel {
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.session.serverUrl
        }

        Button {
            objectName: "signOutButton"
            anchors.horizontalCenter: parent.horizontalCenter
            kind: Button.Kind.Danger
            iconName: "signOut"
            text: qsTr("Sign out")
            onClicked: root.session.signOut()
        }
    }
}
