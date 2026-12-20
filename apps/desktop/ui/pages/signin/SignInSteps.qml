import QtQuick
import Halo.App
import Halo.Ui

// What the current sign-in step offers: asking the server, the browser
// button, the account form, a form for a server of the person's own, the
// waits, the "You're all set" moment, and the ways a sign-in ends badly.
Column {
    id: root

    required property SignInController controller
    required property AppSession session

    readonly property int step: controller.step
    readonly property string accent: "#60cdff"

    spacing: 10

    // Halo without an account could not get ready: said under its button.
    property bool withoutAccountFailed: false

    Connections {
        target: root.session

        function onWithoutAccountFailed() {
            root.withoutAccountFailed = true
        }
    }

    // A session that ended takes the last person's details with it.
    Connections {
        target: root.controller

        function onFormsCleared() {
            localUser.text = ""
            localPassword.text = ""
            customUser.text = ""
            customPassword.text = ""
            customForm.usePassword = false
        }
    }

    // Asking the server, or getting Halo ready on this PC.
    SignInStatus {
        anchors.horizontalCenter: parent.horizontalCenter
        visible: root.step === SignInController.Discovering || root.session.preparingWithoutAccount
        text: root.session.preparingWithoutAccount ? qsTr("GETTING HALO READY ON THIS PC")
                                                   : qsTr("CONNECTING TO HALO")
        spinner: true
    }

    // The browser method.
    Label {
        width: parent.width
        visible: root.step === SignInController.Browser && root.controller.error.length > 0
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: root.controller.error
        font.pixelSize: 13
        color: "#ff99a4"
    }

    SignInButton {
        width: parent.width
        visible: root.step === SignInController.Browser
        text: root.controller.browserLabel
        iconName: "openInNewWindow"
        onClicked: root.controller.startBrowser()
    }

    // The built-in server's own accounts.
    Column {
        id: localForm

        width: parent.width
        spacing: 10
        visible: root.step === SignInController.Local

        SignInField {
            id: localUser

            objectName: "localUser"
            width: parent.width
            label: qsTr("Username")
            onAccepted: localPassword.focusField()
        }

        SignInField {
            id: localPassword

            objectName: "localPassword"
            width: parent.width
            label: qsTr("Password")
            secret: true
            onAccepted: submit.clicked()
        }

        Label {
            width: parent.width
            visible: root.controller.error.length > 0
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: root.controller.error
            font.pixelSize: 13
            color: "#ff99a4"
        }

        SignInButton {
            id: submit

            objectName: "localSubmit"
            width: parent.width
            text: qsTr("Sign in")
            onClicked: root.controller.submitLocal(localUser.text, localPassword.text)
        }

        SignInLink {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Use another server")
            onClicked: root.controller.openCustom()
        }

        onVisibleChanged: {
            if (visible)
                localUser.focusField()
        }
    }

    // A server of the person's own: its address, then single sign-on or its
    // own accounts.
    Column {
        id: customForm

        // The username and password fields are open.
        property bool usePassword: false

        width: parent.width
        spacing: 10
        visible: root.step === SignInController.Custom

        SignInTabs {
            objectName: "customMethod"
            width: parent.width
            labels: [qsTr("Single sign-on"), qsTr("Username & password")]
            currentIndex: customForm.usePassword ? 1 : 0
            onActivated: index => {
                customForm.usePassword = index === 1
                customServer.focusField()
            }
        }

        Item {
            width: 1
            height: 4
        }

        SignInField {
            id: customServer

            width: parent.width
            label: qsTr("Server address")
            placeholder: "https://your-server.example"
            onAccepted: {
                if (customForm.usePassword)
                    customUser.focusField()
                else
                    customSingleSignOn.clicked()
            }
        }

        SignInField {
            id: customUser

            width: parent.width
            visible: customForm.usePassword
            label: qsTr("Username")
            onAccepted: customPassword.focusField()
        }

        SignInField {
            id: customPassword

            width: parent.width
            visible: customForm.usePassword
            label: qsTr("Password")
            secret: true
            onAccepted: customSubmit.clicked()
        }

        Label {
            width: parent.width
            visible: root.controller.error.length > 0
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: root.controller.error
            font.pixelSize: 13
            color: "#ff99a4"
        }

        SignInButton {
            id: customSingleSignOn

            objectName: "customSingleSignOn"
            width: parent.width
            visible: !customForm.usePassword
            iconName: "openInNewWindow"
            text: qsTr("Continue")
            onClicked: root.controller.submitCustomSingleSignOn(customServer.text)
        }

        SignInButton {
            id: customSubmit

            width: parent.width
            visible: customForm.usePassword
            text: qsTr("Sign in")
            onClicked: root.controller.submitCustom(customServer.text, customUser.text,
                                                    customPassword.text)
        }

        SignInLink {
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.controller.backLabel
            onClicked: {
                customForm.usePassword = false
                root.controller.closeCustom()
            }
        }

        onVisibleChanged: {
            if (!visible)
                return
            // Filled once, not bound: a binding would put the remembered
            // server back over what was typed at every step of a sign-in.
            if (customServer.text.length === 0)
                customServer.text = root.controller.lastServer
            if (customServer.text.length === 0 || !customForm.usePassword)
                customServer.focusField()
            else
                customUser.focusField()
        }
    }

    // Waiting on the server or the browser.
    Column {
        id: waiting

        readonly property bool local: root.step === SignInController.WaitingLocal

        width: parent.width
        spacing: 12
        visible: root.step === SignInController.WaitingLocal
                 || root.step === SignInController.WaitingBrowser

        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: waiting.local ? qsTr("Signing in") : qsTr("Check your browser")
            font.pixelSize: 20
            font.weight: Font.DemiBold
            color: "#ffffff"
        }

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: waiting.local ? qsTr("Halo is checking your account with your server.")
                                : qsTr("We opened a sign-in page in your browser. Approve it there and Halo carries on by itself.")
            font.pixelSize: 14
            color: "#ccffffff"
        }

        SignInStatus {
            anchors.horizontalCenter: parent.horizontalCenter
            text: waiting.local ? qsTr("CHECKING ACCOUNT") : qsTr("WAITING FOR BROWSER")
            spinner: true
        }

        SignInButton {
            width: parent.width
            visible: !waiting.local
            primary: false
            enabled: root.controller.authUrl.length > 0
            text: qsTr("Open the link again")
            onClicked: root.controller.openAuthUrl()
        }

        SignInLink {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: !waiting.local
            text: qsTr("Cancel")
            onClicked: root.controller.cancelBrowser()
        }
    }

    // Signed in: the moment before the app opens.
    Column {
        width: parent.width
        spacing: 12
        visible: root.step === SignInController.SignedIn

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("You’re all set")
            font.pixelSize: 22
            font.weight: Font.DemiBold
            color: "#ffffff"
        }

        Rectangle {
            width: parent.width
            height: 72
            radius: 12
            color: "#0bffffff"
            border.width: PixelAlign.grid.pixels(1)
            PixelAlign.enabled: true
            border.color: "#1affffff"

            Row {
                anchors.verticalCenter: parent.verticalCenter
                x: 14
                spacing: 14

                Rectangle {
                    width: 44
                    height: 44
                    radius: 22
                    gradient: Gradient {
                        GradientStop {
                            position: 0
                            color: "#6fd2ff"
                        }
                        GradientStop {
                            position: 1
                            color: "#2b6fd6"
                        }
                    }

                    AppText {
                        anchors.centerIn: parent
                        text: (root.controller.accountName || "H").charAt(0).toUpperCase()
                        color: "#00131d"
                        font.family: HaloTheme.sansFamily
                        font.pixelSize: 18
                        font.bold: true
                    }
                }

                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 4

                    Label {
                        visible: root.controller.accountName.length > 0
                        text: root.controller.accountName
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                        color: "#ffffff"
                    }

                    AppText {
                        text: root.controller.accountLabel
                        textFormat: Text.PlainText
                        color: root.accent
                        font.family: HaloTheme.monoFamily
                        font.pixelSize: 11
                        font.weight: Font.Medium
                        font.letterSpacing: 1.32
                    }
                }
            }
        }

        ProgressBar {
            width: parent.width
        }

        SignInStatus {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("OPENING YOUR LIBRARY…")
        }
    }

    // The person said no, or took too long.
    Column {
        width: parent.width
        spacing: 12
        visible: root.step === SignInController.Declined || root.step === SignInController.Expired

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: root.step === SignInController.Declined ? qsTr("Sign-in was declined")
                                                          : qsTr("Sign-in request expired")
            font.pixelSize: 20
            font.weight: Font.DemiBold
            color: "#ffffff"
        }

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: root.step === SignInController.Declined
                  ? qsTr("You can try again whenever you’re ready.")
                  : qsTr("This sign-in request has expired. Start a new one to continue.")
            font.pixelSize: 14
            color: "#ccffffff"
        }

        SignInButton {
            width: parent.width
            text: qsTr("Try again")
            onClicked: root.controller.startBrowser()
        }
    }

    // A mode this build cannot sign in to.
    Column {
        width: parent.width
        spacing: 12
        visible: root.step === SignInController.Unsupported

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("This build can’t sign in here")
            font.pixelSize: 20
            font.weight: Font.DemiBold
            color: "#ffffff"
        }

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: qsTr("This server signs in with “%1”, which this build of Halo doesn’t include.").arg(root.controller.unsupportedMode)
            font.pixelSize: 14
            color: "#ccffffff"
        }

        SignInButton {
            width: parent.width
            text: qsTr("Retry")
            onClicked: root.controller.discover()
        }
    }

    // Halo could not be reached.
    Column {
        id: unreachable

        property bool detailsOpen: false

        width: parent.width
        spacing: 10
        visible: root.step === SignInController.Unreachable

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("Can’t reach Halo")
            font.pixelSize: 20
            font.weight: Font.DemiBold
            color: "#ffffff"
        }

        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("Check your connection and try again.")
            font.pixelSize: 14
            color: "#ccffffff"
        }

        SignInButton {
            width: parent.width
            text: qsTr("Try again")
            onClicked: root.controller.discover()
        }
    }

    // Halo without an account: everything kept on this PC. From a resting
    // step, never while credentials are on their way or a form is open.
    Column {
        width: parent.width
        spacing: 10
        visible: root.session.offersWithoutAccount && !root.session.preparingWithoutAccount
                 && (root.step === SignInController.Discovering
                     || root.step === SignInController.Unreachable
                     || root.step === SignInController.Unsupported
                     || root.step === SignInController.Local
                     || root.step === SignInController.Browser
                     || root.step === SignInController.Declined
                     || root.step === SignInController.Expired)

        SignInButton {
            objectName: "withoutAccount"
            width: parent.width
            primary: false
            text: root.session.withoutAccount ? qsTr("Back to Halo")
                                              : qsTr("Continue without an account")
            onClicked: {
                root.withoutAccountFailed = false
                if (root.session.withoutAccount)
                    root.session.cancelSignIn()
                else
                    root.session.continueWithoutAccount()
            }
        }

        Label {
            width: parent.width
            visible: root.withoutAccountFailed
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: qsTr("Halo couldn’t get ready on this PC. Try again.")
            font.pixelSize: 13
            color: "#ff99a4"
        }
    }

    // The person's own server, from every resting step.
    SignInLink {
        anchors.horizontalCenter: parent.horizontalCenter
        visible: root.step === SignInController.Discovering
                 || root.step === SignInController.Unreachable
                 || root.step === SignInController.Unsupported
                 || root.step === SignInController.Browser
        text: qsTr("Use your own server")
        onClicked: root.controller.openCustom()
    }

    SignInLink {
        anchors.horizontalCenter: parent.horizontalCenter
        visible: root.step === SignInController.Unreachable
        ink: "#9effffff"
        iconName: unreachable.detailsOpen ? "chevronDown" : "chevronRight"
        text: qsTr("Technical details")
        onClicked: unreachable.detailsOpen = !unreachable.detailsOpen
    }

    Rectangle {
        width: parent.width
        visible: root.step === SignInController.Unreachable && unreachable.detailsOpen
        height: detailText.implicitHeight + 20
        radius: 8
        color: "#4d000000"

        AppText {
            id: detailText

            x: 12
            y: 10
            width: parent.width - 24
            wrapMode: Text.WrapAnywhere
            textFormat: Text.PlainText
            text: root.controller.detail
            color: "#9effffff"
            font.family: HaloTheme.monoFamily
            font.pixelSize: 12
        }
    }
}
