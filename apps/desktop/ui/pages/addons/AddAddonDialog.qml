import QtQuick
import Halo.App
import Halo.Ui

// Adding an add-on, in two steps: its address, then what it adds, read from
// its manifest before anything is installed, with Install there. Drawn as
// the app's dialogs are (the same box, scrim and button row), over the whole
// window under the title bar: put it beside the `DialogHost` and fill the
// same area.
//
// The address stays in the field until the add-on is installed: it often
// carries a key, and a failed step must not lose it. It is never echoed
// anywhere else.
FocusScope {
    id: root

    required property SettingsModel model

    /// "address", or "preview" once the add-on has been read.
    property string step: "address"
    /// The add-on as read: `SettingsModel.addonPreviewed`'s map.
    property var preview: null
    property bool busy: false
    property string error: ""
    readonly property bool open: visible && !closing
    property bool closing: false
    /// What had focus before the dialog took it.
    property Item previousFocus: null

    function show() {
        closeTimer.stop()
        closing = false
        step = "address"
        preview = null
        busy = false
        error = ""
        address.text = ""
        previousFocus = Window.window ? Window.window.activeFocusItem : null
        visible = true
        address.forceActiveFocus(Qt.TabFocusReason)
    }

    function close() {
        if (!visible || closing)
            return
        root.model.cancelPreview()
        closing = true
        closeTimer.start()
    }

    function next() {
        if (busy || address.text.trim().length === 0)
            return
        error = ""
        busy = true
        root.model.previewAddon(address.text)
    }

    function install() {
        if (busy || preview === null)
            return
        error = ""
        busy = true
        root.model.addAddon(preview.url, false)
    }

    function back() {
        if (busy)
            return
        error = ""
        step = "address"
        address.forceActiveFocus(Qt.TabFocusReason)
    }

    visible: false
    enabled: visible && !closing

    Connections {
        target: root.model
        enabled: root.visible

        function onAddonPreviewed(preview, error) {
            if (!root.busy || root.step !== "address")
                return
            root.busy = false
            if (error.length > 0) {
                root.error = error
                return
            }
            root.preview = preview
            root.step = "preview"
            primaryButton.forceActiveFocus(Qt.TabFocusReason)
        }

        function onActionFinished(what, error) {
            if (what !== "addons" || !root.busy || root.step !== "preview")
                return
            root.busy = false
            if (error.length > 0) {
                root.error = error
                return
            }
            root.close()
        }
    }

    // The close animation runs for this long before the dialog goes.
    Timer {
        id: closeTimer

        interval: 83
        onTriggered: {
            root.visible = false
            root.closing = false
            address.text = ""
            if (root.previousFocus)
                root.previousFocus.forceActiveFocus()
            root.previousFocus = null
        }
    }

    // Modal: no key reaches the page underneath, Escape closes, Tab moves
    // between the dialog's own controls.
    Keys.onPressed: event => {
        event.accepted = true
        if (event.key === Qt.Key_Escape) {
            root.close()
            return
        }
        if (event.key !== Qt.Key_Tab && event.key !== Qt.Key_Backtab)
            return
        const stops = [address, primaryButton, closeButton].filter(item => item.visible && item.enabled)
        if (stops.length < 2)
            return
        const at = stops.findIndex(item => item.activeFocus)
        const back = event.key === Qt.Key_Backtab
        stops[(at + (back ? stops.length - 1 : 1)) % stops.length].forceActiveFocus(Qt.TabFocusReason)
    }

    Rectangle {
        anchors.fill: parent
        color: "#4d000000"
        opacity: root.open ? 1 : 0

        Behavior on opacity {
            NumberAnimation {
                duration: 83
            }
        }

        // Swallows every press and scroll aimed at the page underneath.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            hoverEnabled: true
            onWheel: wheel => wheel.accepted = true
        }
    }

    Item {
        id: box

        anchors.centerIn: parent
        width: Math.min(480, root.width - 48)
        height: Math.min(root.height - 48, content.implicitHeight + 46 + commands.height + 1)
        opacity: root.open ? 1 : 0
        scale: root.open ? 1 : 1.05

        Behavior on opacity {
            NumberAnimation {
                duration: 83
            }
        }
        Behavior on scale {
            NumberAnimation {
                duration: root.closing ? 83 : 250
                easing.type: root.closing ? Easing.Linear : Easing.OutExpo
            }
        }

        FlyoutSurface {
            anchors.fill: parent
            fill: HaloTheme.palette.flyoutSurface
            shadowOffset: 32
            shadowBlur: 1
            shadowOpacity: HaloTheme.dark ? 0.56 : 0.19
        }

        Flickable {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: rule.top
            anchors.margins: 1
            contentHeight: content.implicitHeight + 46
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Column {
                id: content

                x: 23
                y: 23
                width: parent.width - 46
                spacing: 14

                // The address.
                Label {
                    visible: root.step === "address"
                    width: parent.width
                    text: qsTr("Add an add-on")
                    font.family: HaloTheme.displayFamily
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                }

                Column {
                    visible: root.step === "address"
                    width: parent.width
                    spacing: 6

                    Label {
                        text: qsTr("Its address")
                        font.pixelSize: 13
                        color: HaloTheme.palette.textSecondary
                    }

                    TextField {
                        id: address

                        objectName: "addAddonAddress"
                        width: parent.width
                        placeholderText: qsTr("https://…/manifest.json")
                        enabled: !root.busy
                        onAccepted: root.next()
                    }
                }

                // What it adds.
                Row {
                    visible: root.step === "preview"
                    width: parent.width
                    spacing: 18

                    AddonLogo {
                        id: previewLogo

                        width: 76
                        height: 76
                        radius: 18
                        source: root.preview ? root.preview.logo : ""
                    }

                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - previewLogo.width - 18
                        spacing: 4

                        Label {
                            width: parent.width
                            text: root.preview && root.preview.name.length > 0 ? root.preview.name
                                                                               : qsTr("Unnamed add-on")
                            font.family: HaloTheme.displayFamily
                            font.pixelSize: 20
                            font.weight: Font.DemiBold
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }

                        Label {
                            width: parent.width
                            visible: text.length > 0
                            text: {
                                if (!root.preview)
                                    return ""
                                return [root.preview.version.length > 0 ? "v" + root.preview.version : "",
                                        root.preview.catalogCount > 0
                                        ? qsTr("%n catalog(s)", "", root.preview.catalogCount) : ""]
                                       .filter(part => part.length > 0).join(" · ")
                            }
                            font.family: HaloTheme.monoFamily
                            font.pixelSize: 11
                            color: HaloTheme.palette.textTertiary
                        }
                    }
                }

                AddonKinds {
                    visible: root.step === "preview" && root.preview !== null && root.preview.kinds.length > 0
                    width: parent.width
                    kinds: root.preview ? root.preview.kinds : []
                }

                // Nothing Halo can use: said before it is installed.
                Label {
                    visible: root.step === "preview" && root.preview !== null && root.preview.kinds.length === 0
                    width: parent.width
                    wrapMode: Text.Wrap
                    text: qsTr("This add-on doesn't declare anything Halo uses: no catalogs, details, streams or subtitles.")
                    font.pixelSize: 13
                    color: HaloTheme.palette.textSecondary
                }

                AddonFacts {
                    visible: root.step === "preview" && rows.length > 0
                    width: parent.width
                    labelWidth: 80
                    rows: root.preview ? [
                        { label: qsTr("For"), value: root.preview.forLine },
                        { label: qsTr("Catalogs"), value: root.preview.catalogNames.join(", ") }
                    ].filter(row => row.value.length > 0) : []
                }

                Label {
                    width: parent.width
                    wrapMode: Text.Wrap
                    visible: text.length > 0
                    text: root.error.length > 0 ? root.error
                                                : root.step === "address"
                                                  ? qsTr("You'll see what it adds before installing it.") : ""
                    color: root.error.length > 0 ? HaloTheme.palette.critical : HaloTheme.palette.textSecondary
                    font.pixelSize: 13
                }
            }
        }

        Rectangle {
            id: rule

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: commands.top
            anchors.leftMargin: 1
            anchors.rightMargin: 1
            height: PixelAlign.hairline
            PixelAlign.enabled: true
            color: HaloTheme.palette.cardStroke
        }

        // Two equal columns, as in every dialog of the app.
        Item {
            id: commands

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 80

            readonly property real columnWidth: (width - 48 - 8) / 2

            Button {
                id: primaryButton

                objectName: "addAddonPrimary"
                x: 24
                y: 24
                width: commands.columnWidth
                kind: Button.Kind.Accent
                enabled: !root.busy && (root.step === "preview" || address.text.trim().length > 0)
                text: {
                    if (root.step === "address")
                        return root.busy ? qsTr("Checking…") : qsTr("Next")
                    return root.busy ? qsTr("Installing…") : qsTr("Install")
                }
                onClicked: root.step === "address" ? root.next() : root.install()
            }

            Button {
                id: closeButton

                x: 24 + commands.columnWidth + 8
                y: 24
                width: commands.columnWidth
                enabled: !(root.busy && root.step === "preview")
                text: root.step === "address" ? qsTr("Cancel") : qsTr("Back")
                onClicked: root.step === "address" ? root.close() : root.back()
            }
        }
    }
}
