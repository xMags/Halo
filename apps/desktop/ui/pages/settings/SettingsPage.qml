pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import QtQuick.Dialogs
import Halo.App
import Halo.Ui

// Settings: one scrolling page of sections. Synced preferences go to the
// server (last write wins) and so follow the account; the rest belong to this
// PC. Signing out is the one destructive control here, and it is red.
Item {
    id: root

    required property SettingsModel model
    required property AppSession session
    /// The viewer's own TMDB key, for people search without an account.
    required property TmdbKeyModel tmdbKey
    required property ThemeContext theme
    required property Navigator navigator
    required property Breakpoints breakpoints
    required property var dialogs
    /// The account's profile picture (a file on this PC), or empty.
    property string accountPicture: ""
    /// The app's updates and the retired app it replaces; null in the gallery.
    property Updates updates: null
    property OldAppNotice oldApp: null

    /// What About says after the version: where updates stand.
    function updateStatus() {
        if (updates === null)
            return ""
        switch (updates.state) {
        case Updates.Checking:
            return qsTr("Checking for updates")
        case Updates.UpToDate:
            return qsTr("Up to date")
        case Updates.Downloading:
            return qsTr("Downloading Halo %1 · %2%").arg(updates.version).arg(updates.progress)
        case Updates.Ready:
            return qsTr("Halo %1 is ready").arg(updates.version)
        case Updates.Restarting:
            return qsTr("Restarting to update")
        case Updates.CheckFailed:
            return qsTr("Couldn't check for updates")
        case Updates.DownloadFailed:
            return qsTr("Couldn't download Halo %1").arg(updates.version)
        case Updates.RestartFailed:
            return qsTr("Couldn't restart to update. Try again.")
        default:
            return ""
        }
    }

    readonly property real gutter: breakpoints.gutter

    // The server's status is checked afresh each time the page opens, and
    // once the account is in if the page was already open.
    onVisibleChanged: if (visible) model.refreshAccount()
    Connections {
        target: root.session

        function onAccountChanged() {
            if (root.visible)
                root.model.refreshAccount()
        }
    }

    function languageIndex(code) {
        const list = model.languages
        for (let i = 0; i < list.length; ++i) {
            if (list[i].code === code)
                return i
        }
        return 0
    }

    function languageLabels() {
        return model.languages.map(entry => entry.label)
    }

    // The same list for a second language, where the empty entry means none.
    function secondLanguageLabels() {
        return [qsTr("None")].concat(languageLabels().slice(1))
    }

    function confirmSignOut() {
        dialogs.show({
            title: qsTr("Sign out?"),
            body: qsTr("You will need to sign in again to use this server."),
            primary: qsTr("Sign out"),
            close: qsTr("Cancel"),
            destructive: true
        }, confirmed => {
            if (confirmed)
                session.signOut()
        })
    }

    Connections {
        target: root.model

        function onActionFinished(what, error) {
            if (what === "downloads" && error.length > 0)
                root.dialogs.show({ title: qsTr("Could not change the folder"), body: error, primary: qsTr("OK") }, () => {})
        }
    }

    FolderDialog {
        id: folderPicker

        title: qsTr("Choose where videos are saved")
        currentFolder: root.model.downloadFolderUrl
        onAccepted: root.model.setDownloadFolder(selectedFolder)
    }

    Item {
        id: head

        width: parent.width
        height: 20
    }

    AppText {
        id: pageTitle

        // Where and how every page's title sits (`SectionHeader`).
        x: root.inset
        y: 24
        height: 36
        verticalAlignment: Text.AlignVCenter
        text: qsTr("Settings")
        color: HaloTheme.palette.textPrimary
        font.family: HaloTheme.displayFamily
        font.pixelSize: 28
        font.weight: Font.DemiBold
        font.letterSpacing: -0.3
        textFormat: Text.PlainText
    }

    // The sections, for the rail beside the page: every titled group that shows.
    readonly property var sectionItems: {
        const found = []
        for (const child of sections.children) {
            if (child.heading !== undefined && child.visible)
                found.push(child)
        }
        return found
    }
    // The section the page is scrolled to: the last whose top is above a
    // quarter of the way down, or the last at all once the end is reached.
    readonly property int activeSection: {
        const items = sectionItems
        const reference = scroller.contentY + scroller.height * 0.25
        const atEnd = scroller.contentY + scroller.height >= scroller.contentHeight - 2
        if (atEnd && items.length > 0)
            return items.length - 1
        if (scroller.contentY <= 2)
            return 0
        let active = 0
        for (let i = 0; i < items.length; ++i) {
            if (items[i].y <= reference)
                active = i
        }
        return active
    }
    readonly property bool railShown: width >= 900
    /// The page holds a capped column, the section list and the sections
    /// beside it, centred on a wide window; the title starts with it.
    readonly property real inset: railShown ? Math.max(gutter, (width - (240 + 24 + 760)) / 2)
                                            : Math.max(gutter, (width - 760) / 2)

    Column {
        id: rail

        anchors.top: pageTitle.bottom
        anchors.topMargin: 20
        anchors.left: parent.left
        anchors.leftMargin: root.inset
        width: 240
        spacing: 3
        visible: root.railShown

        Repeater {
            model: root.sectionItems

            delegate: Item {
                id: railRow

                required property var modelData
                required property int index
                readonly property bool active: index === root.activeSection

                width: rail.width
                height: 38

                Rectangle {
                    anchors.fill: parent
                    radius: 5
                    color: railRow.active || railHover.hovered ? HaloTheme.palette.subtleHover : "transparent"
                }

                Icon {
                    x: 14
                    anchors.verticalCenter: parent.verticalCenter
                    name: railRow.modelData.icon
                    size: 16
                    color: HaloTheme.palette.textPrimary
                }

                Rectangle {
                    visible: railRow.active
                    x: 0
                    anchors.verticalCenter: parent.verticalCenter
                    width: 3
                    height: 16
                    radius: 1.5
                    color: HaloTheme.palette.accent
                }

                HoverHandler {
                    id: railHover
                }

                TapHandler {
                    onTapped: scrollTo.start(railRow.modelData.y)
                }

                Label {
                    anchors.left: parent.left
                    anchors.leftMargin: 14 + 16 + 14
                    anchors.verticalCenter: parent.verticalCenter
                    text: railRow.modelData.heading
                    font.pixelSize: 14
                }
            }
        }
    }

    SmoothWheel {
        flickable: scroller
    }

    Flickable {
        id: scroller

        anchors.top: root.railShown ? head.bottom : pageTitle.bottom
        anchors.topMargin: root.railShown ? 0 : 16
        anchors.bottom: parent.bottom
        anchors.left: root.railShown ? rail.right : parent.left
        anchors.right: parent.right
        clip: true
        T.ScrollBar.vertical: ScrollBar {}
        contentWidth: width
        contentHeight: sections.height + 32

        NumberAnimation {
            id: scrollTo

            function start(top) {
                to = Math.max(0, Math.min(top, scroller.contentHeight - scroller.height))
                restart()
            }

            target: scroller
            property: "contentY"
            duration: 180
            easing.type: Easing.OutCubic
        }

        Column {
            id: sections

            x: root.railShown ? 24 : root.inset
            width: Math.min(parent.width - (root.railShown ? 24 : 0) - 2 * root.gutter, 760)
            spacing: 36

            // A titled group of rows on one card.
            component Group: Column {
                id: group

                property string heading
                /// The rail's glyph for this section.
                property string icon: "settings"
                default property alias rows: card.data

                width: parent.width
                spacing: 8

                AppText {
                    text: group.heading
                    color: HaloTheme.palette.textPrimary
                    font.family: HaloTheme.displayFamily
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    lineHeightMode: Text.FixedHeight
                    lineHeight: 28
                    textFormat: Text.PlainText
                }

                Column {
                    id: card

                    width: parent.width
                    spacing: 4
                }
            }

            // One setting: its name and hint on the left, its control on the right.
            component Row2: Item {
                id: row

                property string label
                property string hint
                property string iconName: ""
                default property alias control: slot.data

                width: parent.width
                height: Math.max(66, text.height + 24, slot.height + 24)

                Rectangle {
                    anchors.fill: parent
                    radius: 6
                    color: HaloTheme.palette.cardFill
                    border.width: PixelAlign.grid.pixels(1)
                    PixelAlign.enabled: true
                    border.color: HaloTheme.palette.cardStroke
                }

                Icon {
                    id: glyph

                    x: 16
                    anchors.verticalCenter: parent.verticalCenter
                    visible: row.iconName.length > 0
                    name: row.iconName.length > 0 ? row.iconName : "settings"
                    size: 20
                    color: HaloTheme.palette.textPrimary
                }

                Column {
                    id: text

                    anchors.left: parent.left
                    anchors.leftMargin: row.iconName.length > 0 ? 16 + 20 + 16 : 16
                    anchors.right: slot.left
                    anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2

                    // Centred in the row, the text can start between device
                    // pixels at 125%, every other row, and its glyphs blur:
                    // each line is drawn from a whole pixel.
                    Label {
                        width: parent.width
                        text: row.label
                        font.pixelSize: 14
                        PixelAlign.enabled: true
                        PixelAlign.baseline: true
                        elide: Text.ElideRight
                    }

                    Label {
                        width: parent.width
                        visible: row.hint.length > 0
                        text: row.hint
                        font.pixelSize: 12
                        color: HaloTheme.palette.textSecondary
                        PixelAlign.enabled: true
                        PixelAlign.baseline: true
                        wrapMode: Text.WordWrap
                    }
                }

                Item {
                    id: slot

                    anchors.right: parent.right
                    anchors.rightMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    width: childrenRect.width
                    height: childrenRect.height
                }
            }

            Group {
                heading: qsTr("Account")
                icon: "person"

                // Who is signed in, and where.
                Rectangle {
                    width: parent.width
                    height: 96
                    radius: 6
                    color: HaloTheme.palette.cardFill
                    border.width: PixelAlign.grid.pixels(1)
                    PixelAlign.enabled: true
                    border.color: HaloTheme.palette.cardStroke

                    Rectangle {
                        id: avatar

                        x: 16
                        anchors.verticalCenter: parent.verticalCenter
                        width: 64
                        height: 64
                        radius: 32
                        color: HaloTheme.palette.accentTint

                        // Halo without an account has no name: a person glyph instead.
                        Icon {
                            anchors.centerIn: parent
                            visible: root.session.withoutAccount
                            name: "person"
                            size: 28
                            color: HaloTheme.palette.accent
                        }

                        AppText {
                            anchors.centerIn: parent
                            visible: !root.session.withoutAccount
                            text: root.session.accountName.split(/\s+/).filter(part => part.length > 0).slice(0, 2)
                                  .map(part => part[0].toUpperCase()).join("")
                            color: HaloTheme.palette.accent
                            font.family: HaloTheme.displayFamily
                            font.pixelSize: 24
                            font.weight: Font.DemiBold
                            textFormat: Text.PlainText
                        }

                        // The profile picture over the initials, at its own
                        // pixels, once it has arrived.
                        ArtImage {
                            anchors.fill: parent
                            radius: 32
                            visible: !root.session.withoutAccount && root.accountPicture.length > 0 && loaded
                            source: root.accountPicture
                            placeholder: "person"
                        }
                    }

                    Column {
                        x: avatar.x + avatar.width + 18
                        anchors.verticalCenter: parent.verticalCenter
                        width: serverPill.x - x - 16
                        spacing: 4

                        AppText {
                            width: parent.width
                            elide: Text.ElideRight
                            text: root.session.withoutAccount ? qsTr("This PC") : root.session.accountName
                            color: HaloTheme.palette.textPrimary
                            font.family: HaloTheme.sansFamily
                            font.pixelSize: 18
                            font.weight: Font.DemiBold
                            textFormat: Text.PlainText
                        }

                        MonoLabel {
                            width: parent.width
                            elide: Text.ElideRight
                            text: root.session.withoutAccount ? qsTr("NOT SIGNED IN") : root.session.accountLabel
                        }
                    }

                    // Whether the server answers, and how fast: checked each
                    // time the page opens. Said in words, not colour alone.
                    Rectangle {
                        id: serverPill

                        readonly property string health: root.model.serverState

                        anchors.right: parent.right
                        anchors.rightMargin: 16
                        anchors.verticalCenter: parent.verticalCenter
                        visible: health.length > 0 && !root.session.withoutAccount
                        width: pillText.implicitWidth + 22
                        height: 28
                        radius: 14
                        color: health === "connected" ? HaloTheme.palette.successTint
                             : health === "unreachable" ? HaloTheme.palette.criticalTint
                             : HaloTheme.palette.subtleHover

                        AppText {
                            id: pillText

                            anchors.centerIn: parent
                            text: serverPill.health === "connected"
                                  ? qsTr("CONNECTED · %1 MS").arg(root.model.serverLatency)
                                  : serverPill.health === "unreachable" ? qsTr("UNREACHABLE") : qsTr("CHECKING…")
                            color: serverPill.health === "connected" ? HaloTheme.palette.success
                                 : serverPill.health === "unreachable" ? HaloTheme.palette.critical
                                 : HaloTheme.palette.textTertiary
                            font.family: HaloTheme.monoFamily
                            font.pixelSize: 12
                            font.bold: true
                            textFormat: Text.PlainText
                        }
                    }
                }

                // What the plan still plays, on a server that counts it.
                Row2 {
                    objectName: "playsLeft"
                    visible: root.model.allowance.meter.text !== undefined
                    label: root.model.allowance.meter.text || ""
                    iconName: "clock"
                    hint: root.model.allowance.meter.detail || ""

                    PlayMeterBars {
                        meter: root.model.allowance.meter
                        barWidth: 34
                    }
                }

                // Signing out is destructive: red.
                Row2 {
                    visible: !root.session.withoutAccount
                    label: qsTr("Sign out")
                    iconName: "signOut"
                    hint: qsTr("Library, watch progress and add-on order sync through this server")

                    Button {
                        kind: Button.Kind.Danger
                        text: qsTr("Sign out")
                        onClicked: root.confirmSignOut()
                    }
                }

                // Without an account, signing in is the way to sync.
                Row2 {
                    visible: root.session.withoutAccount
                    label: qsTr("Sign in to sync")
                    iconName: "sync"
                    hint: qsTr("Your library, watch progress and add-ons are kept on this PC. Sign in to sync them across your devices.")

                    Button {
                        objectName: "signInToSync"
                        kind: Button.Kind.Accent
                        text: qsTr("Sign in")
                        onClicked: root.session.startSignIn()
                    }
                }

                // People search without an account asks TMDB with the
                // viewer's own key, which is never shown again once saved.
                Row2 {
                    visible: root.session.withoutAccount
                    label: qsTr("People search")
                    iconName: "person"
                    hint: qsTr("Find actors, directors and writers, and open IMDb and TVDB links, with your own TMDB key.")

                    Row {
                        spacing: 8

                        // Saved: said in words, with a way to remove it.
                        Row {
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 10
                            visible: root.tmdbKey.status === "working"

                            Icon {
                                anchors.verticalCenter: parent.verticalCenter
                                name: "check"
                                size: 14
                                color: HaloTheme.palette.success
                            }

                            Label {
                                anchors.verticalCenter: parent.verticalCenter
                                text: qsTr("Key saved")
                                font.pixelSize: 13
                            }

                            Button {
                                kind: Button.Kind.Danger
                                text: qsTr("Remove")
                                onClicked: root.tmdbKey.remove()
                            }
                        }

                        TextField {
                            id: tmdbKeyField

                            visible: root.tmdbKey.status !== "working"
                            width: Math.min(280, Math.max(160, root.width - 560))
                            echoMode: TextInput.Password
                            placeholderText: qsTr("API key or read access token")
                            onTextEdited: root.tmdbKey.clearMessage()
                            onAccepted: tmdbKeySave.clicked()

                            // A key that went in leaves nothing typed behind.
                            Connections {
                                target: root.tmdbKey

                                function onChanged() {
                                    if (root.tmdbKey.status === "working")
                                        tmdbKeyField.clear()
                                }
                            }
                        }

                        Button {
                            id: tmdbKeySave

                            visible: root.tmdbKey.status !== "working"
                            kind: Button.Kind.Accent
                            enabled: !root.tmdbKey.busy && tmdbKeyField.text.trim().length > 0
                            text: root.tmdbKey.busy ? qsTr("Checking…") : qsTr("Save")
                            onClicked: root.tmdbKey.save(tmdbKeyField.text)
                        }
                    }
                }

                // What the last save said, where to get a key, and the
                // credit TMDB asks every app using its API to show.
                Column {
                    width: parent.width
                    visible: root.session.withoutAccount
                    spacing: 2

                    Label {
                        width: parent.width
                        leftPadding: 16
                        visible: root.tmdbKey.message.length > 0
                        text: root.tmdbKey.message
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        color: root.tmdbKey.messageIsError ? HaloTheme.palette.critical
                                                           : HaloTheme.palette.textSecondary
                    }

                    Row {
                        leftPadding: 8
                        spacing: 4

                        LinkButton {
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Get a free key")
                            onClicked: root.tmdbKey.openKeyPage()
                        }

                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("This product uses the TMDB API but is not endorsed or certified by TMDB.")
                            font.pixelSize: 12
                            color: HaloTheme.palette.textTertiary
                        }
                    }
                }
            }

            Group {
                heading: qsTr("Appearance")
                icon: "theme"

                // The theme, chosen from three small pictures of the window.
                Rectangle {
                    width: parent.width
                    height: themeColumn.height + 28
                    radius: 6
                    color: HaloTheme.palette.cardFill
                    border.width: PixelAlign.grid.pixels(1)
                    PixelAlign.enabled: true
                    border.color: HaloTheme.palette.cardStroke

                    Column {
                        id: themeColumn

                        x: 16
                        y: 14
                        width: parent.width - 32
                        spacing: 14

                        Row {
                            spacing: 16

                            Icon {
                                anchors.verticalCenter: parent.verticalCenter
                                name: "theme"
                                size: 20
                                color: HaloTheme.palette.textPrimary
                            }

                            Column {
                                spacing: 2

                                Label {
                                    text: qsTr("Theme")
                                    font.pixelSize: 14
                                }

                                Label {
                                    text: Qt.platform.os === "windows"
                                          ? qsTr("System follows your Windows setting")
                                          : qsTr("System follows your desktop's light or dark style")
                                    font.pixelSize: 12
                                    color: HaloTheme.palette.textSecondary
                                }
                            }
                        }

                        Row {
                            id: themeTiles

                            // Under the label, as in the other rows.
                            x: 20 + 16
                            // To the card's right padding: the three tiles
                            // share the width.
                            width: parent.width - x
                            spacing: 8

                            Repeater {
                                // Light, Dark and System, with the theme's own choice index.
                                model: [{ label: qsTr("Light"), choice: 1 }, { label: qsTr("Dark"), choice: 2 },
                                        { label: qsTr("System"), choice: 0 }]

                                T.AbstractButton {
                                    id: tile

                                    required property var modelData
                                    readonly property bool chosen: root.theme.choice === modelData.choice

                                    width: Math.floor((themeTiles.width - themeTiles.spacing * 2) / 3)
                                    height: 128
                                    focusPolicy: Qt.TabFocus
                                    Accessible.role: Accessible.RadioButton
                                    Accessible.name: modelData.label
                                    Accessible.checked: chosen
                                    onClicked: root.theme.choice = modelData.choice

                                    // A tiny window in the theme's colours.
                                    component Preview: Rectangle {
                                        property bool dark: false

                                        radius: 4
                                        color: dark ? "#202020" : "#f3f3f3"
                                        border.width: PixelAlign.grid.pixels(1)
                                        PixelAlign.enabled: true
                                        border.color: dark ? "#3a3a3a" : "#d6d6d6"
                                        clip: true

                                        Rectangle {
                                            x: 6
                                            y: 6
                                            width: 22
                                            height: parent.height - 12
                                            radius: 2
                                            color: parent.dark ? "#2b2b2b" : "#e5e5e5"
                                        }

                                        Rectangle {
                                            x: 34
                                            y: 10
                                            width: parent.width - 46
                                            height: 6
                                            radius: 3
                                            color: parent.dark ? "#5a5a5a" : "#c8c8c8"
                                        }

                                        Rectangle {
                                            x: 34
                                            y: 22
                                            width: (parent.width - 46) * 0.7
                                            height: 6
                                            radius: 3
                                            color: parent.dark ? "#5a5a5a" : "#c8c8c8"
                                        }

                                        Rectangle {
                                            x: 34
                                            y: 34
                                            width: (parent.width - 46) * 0.45
                                            height: 6
                                            radius: 3
                                            color: HaloTheme.palette.accent
                                        }
                                    }

                                    background: Rectangle {
                                        radius: 6
                                        color: tile.chosen ? HaloTheme.palette.accentTint
                                                           : (tile.hovered ? HaloTheme.palette.subtleHover : HaloTheme.palette.controlFill)
                                        border.width: PixelAlign.grid.pixels(tile.chosen ? 2 : 1)
                                        PixelAlign.enabled: true
                                        border.color: tile.chosen ? HaloTheme.palette.accent : HaloTheme.palette.controlStroke

                                        FocusRing {
                                            controlRadius: 6
                                            visible: tile.visualFocus
                                        }
                                    }

                                    contentItem: Item {
                                        Preview {
                                            visible: tile.modelData.choice !== 0
                                            x: 12
                                            y: 12
                                            width: tile.width - 24
                                            height: 72
                                            dark: tile.modelData.choice === 2
                                        }

                                        // System: half light, half dark.
                                        Item {
                                            visible: tile.modelData.choice === 0
                                            x: 12
                                            y: 12
                                            width: tile.width - 24
                                            height: 72

                                            Preview {
                                                anchors.fill: parent
                                            }

                                            Item {
                                                x: parent.width / 2
                                                width: parent.width / 2
                                                height: parent.height
                                                clip: true

                                                Preview {
                                                    x: -parent.x
                                                    width: parent.parent.width
                                                    height: parent.height
                                                    dark: true
                                                }
                                            }
                                        }

                                        AppText {
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            y: 12 + 72 + 12
                                            text: tile.modelData.label
                                            color: HaloTheme.palette.textPrimary
                                            font.family: HaloTheme.sansFamily
                                            font.pixelSize: 13
                                            textFormat: Text.PlainText
                                            PixelAlign.enabled: true
                                            PixelAlign.baseline: true
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Linux only: elsewhere the system's display scale is the one to use.
                Row2 {
                    visible: root.model.interfaceScaleOffered
                    label: qsTr("Interface size")
                    iconName: "textSize"
                    hint: root.model.interfaceScalePending ? qsTr("Restart Halo to apply")
                                                           : qsTr("Makes text and controls larger")

                    Row {
                        spacing: 8

                        Button {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: root.model.interfaceScalePending
                            text: qsTr("Restart")
                            onClicked: root.model.requestRestart()
                        }

                        ComboBox {
                            anchors.verticalCenter: parent.verticalCenter
                            labels: root.model.interfaceScales.map(percent => qsTr("%1%").arg(percent))
                            currentIndex: Math.max(0, root.model.interfaceScales.indexOf(root.model.interfaceScale))
                            onActivated: index => root.model.setInterfaceScale(root.model.interfaceScales[index])
                        }
                    }
                }
            }

            Group {
                heading: qsTr("Playback")
                icon: "play"

                Row2 {
                    label: qsTr("Audio language")
                    iconName: "audio"
                    hint: qsTr("Picked when the file offers a match")
                    enabled: root.model.ready

                    ComboBox {
                        labels: root.languageLabels()
                        currentIndex: root.languageIndex(root.model.audioLanguage)
                        onActivated: index => root.model.setAudioLanguage(root.model.languages[index].code)
                    }
                }

                Row2 {
                    label: qsTr("Second audio language")
                    iconName: "localLanguage"
                    hint: qsTr("When no track speaks the first")
                    enabled: root.model.ready && root.model.audioLanguage.length > 0

                    ComboBox {
                        labels: root.secondLanguageLabels()
                        currentIndex: root.languageIndex(root.model.secondaryAudioLanguage)
                        onActivated: index => root.model.setSecondaryAudioLanguage(root.model.languages[index].code)
                    }
                }

                Row2 {
                    label: qsTr("Subtitle language")
                    iconName: "captions"
                    hint: qsTr("Falls back to add-on results")
                    enabled: root.model.ready

                    ComboBox {
                        labels: root.languageLabels()
                        currentIndex: root.languageIndex(root.model.subtitleLanguage)
                        onActivated: index => root.model.setSubtitleLanguage(root.model.languages[index].code)
                    }
                }

                Row2 {
                    label: qsTr("Second subtitle language")
                    iconName: "localLanguage"
                    hint: qsTr("When none is found in the first")
                    enabled: root.model.ready && root.model.subtitleLanguage.length > 0

                    ComboBox {
                        labels: root.secondLanguageLabels()
                        currentIndex: root.languageIndex(root.model.secondarySubtitleLanguage)
                        onActivated: index => root.model.setSecondarySubtitleLanguage(root.model.languages[index].code)
                    }
                }

                Row2 {
                    label: qsTr("Only these subtitle languages")
                    iconName: "filter"
                    hint: qsTr("Hides subtitles in other languages, the file's own too")
                    enabled: root.model.ready && root.model.subtitleLanguage.length > 0

                    Toggle {
                        checked: root.model.subtitlePreferredOnly
                        onToggled: root.model.setSubtitlePreferredOnly(checked)
                    }
                }

                Row2 {
                    label: qsTr("Play the next episode")
                    iconName: "autoplay"
                    hint: qsTr("Starts the next episode when one ends")
                    enabled: root.model.ready

                    Toggle {
                        checked: root.model.autoplayNextEpisode
                        onToggled: root.model.setAutoplayNextEpisode(checked)
                    }
                }

                Row2 {
                    label: qsTr("Resume where you stopped")
                    iconName: "resume"
                    hint: qsTr("Opens a video at its saved position")

                    Toggle {
                        checked: root.model.resumePlayback
                        onToggled: root.model.setResumePlayback(checked)
                    }
                }

                Row2 {
                    label: qsTr("Quality badge")
                    iconName: "film"
                    hint: qsTr("Shows 4K, HDR and the like in the corner while a video plays")

                    Toggle {
                        objectName: "qualityBadgeToggle"
                        checked: root.model.qualityBadge
                        onToggled: root.model.setQualityBadge(checked)
                    }
                }

                Row2 {
                    label: qsTr("Arrow keys skip")
                    iconName: "keyboard"
                    hint: qsTr("Hold Shift to skip 3 seconds")

                    ComboBox {
                        labels: root.model.seekSteps.map(seconds => qsTr("%1 seconds").arg(seconds))
                        currentIndex: Math.max(0, root.model.seekSteps.indexOf(root.model.seekStep))
                        onActivated: index => root.model.setSeekStep(root.model.seekSteps[index])
                    }
                }

                Row2 {
                    id: decodingRow

                    label: qsTr("Hardware decoding")
                    iconName: "decoding"
                    // Once the graphics card failed here, the line says where
                    // software took over for good, with a way to try again
                    // (a new driver, say).
                    readonly property bool remembered: root.model.hardwareDecoding
                                                      && (root.model.hardwareDecodingOffForAll
                                                          || root.model.hardwareDecodingOff.length > 0)

                    hint: !remembered
                          ? qsTr("Uses the graphics card and switches to software if it fails. Turn off if the picture looks wrong.")
                          : root.model.hardwareDecodingOffForAll
                            ? qsTr("Software on this PC after the graphics card failed.")
                            : qsTr("Software for %1 on this PC after the graphics card failed.")
                                  .arg(root.model.hardwareDecodingOff.join(", "))

                    Row {
                        spacing: 12

                        Button {
                            objectName: "retryHardwareDecoding"
                            anchors.verticalCenter: parent.verticalCenter
                            visible: decodingRow.remembered
                            text: qsTr("Try again")
                            onClicked: root.model.retryHardwareDecoding()
                        }

                        Toggle {
                            anchors.verticalCenter: parent.verticalCenter
                            checked: root.model.hardwareDecoding
                            onToggled: root.model.setHardwareDecoding(checked)
                        }
                    }
                }
            }

            Group {
                heading: qsTr("Home")
                icon: "home"
                visible: root.model.catalogLanguages.length > 0

                Row2 {
                    label: qsTr("Language rows")
                    iconName: "globe"
                    hint: qsTr("Rows such as TMDB's Language row show titles in this language")
                    enabled: root.model.ready

                    ComboBox {
                        labels: [qsTr("Add-on default")].concat(root.model.catalogLanguages)
                        currentIndex: Math.max(0, root.model.catalogLanguages.indexOf(root.model.catalogLanguage) + 1)
                        onActivated: index => root.model.setCatalogLanguage(index === 0 ? "" : root.model.catalogLanguages[index - 1])
                    }
                }
            }

            Group {
                heading: qsTr("Subtitles")
                icon: "captions"

                // The settings below, drawn on a frame of video (from the
                // open movie Sintel, ui/assets/README.md).
                SubtitlePreview {
                    width: parent.width
                    height: Math.round(width * 544 / 1280)
                    framed: true
                    // Follows the slider while it is dragged, before it is saved.
                    scalePercent: Math.round(subtitleSize.value)
                    outlineStep: root.model.subtitleOutline
                    shadow: root.model.subtitleShadow
                    family: root.model.subtitleFont
                    textColor: root.model.subtitleColors[root.model.subtitleColor].color
                    background: root.model.subtitleBackground
                    // Follows the slider while it is dragged, as the size does.
                    raisePercent: Math.round(subtitleRaise.value)
                }

                Row2 {
                    label: qsTr("Font")
                    iconName: "font"
                    enabled: root.model.ready

                    ComboBox {
                        readonly property var families: ["", "Inter", "Source Serif 4", "JetBrains Mono"]

                        labels: [qsTr("Default"), "Inter", qsTr("Serif"), qsTr("Mono")]
                        currentIndex: Math.max(0, families.indexOf(root.model.subtitleFont))
                        onActivated: index => root.model.setSubtitleFont(families[index])
                    }
                }

                Row2 {
                    label: qsTr("Size")
                    iconName: "textSize"
                    hint: qsTr("%1 %").arg(Math.round(subtitleSize.value))
                    enabled: root.model.ready

                    // Saved once a drag ends, not at every step of it (each
                    // save is a request to the server); a key press is one
                    // step and is saved at once.
                    Slider {
                        id: subtitleSize

                        width: 220
                        from: 50
                        to: 200
                        stepSize: 5
                        value: root.model.subtitleScale
                        onMoved: {
                            if (!pressed)
                                root.model.setSubtitleScale(Math.round(value))
                        }
                        onPressedChanged: {
                            if (!pressed && Math.round(value) !== root.model.subtitleScale)
                                root.model.setSubtitleScale(Math.round(value))
                        }
                    }
                }

                Row2 {
                    label: qsTr("Outline")
                    iconName: "textOutline"
                    enabled: root.model.ready

                    ComboBox {
                        labels: [qsTr("None"), qsTr("Thin"), qsTr("Normal"), qsTr("Thick")]
                        currentIndex: root.model.subtitleOutline
                        onActivated: index => root.model.setSubtitleOutline(index)
                    }
                }

                Row2 {
                    label: qsTr("Shadow")
                    iconName: "shadow"
                    enabled: root.model.ready

                    Toggle {
                        checked: root.model.subtitleShadow
                        onToggled: root.model.setSubtitleShadow(checked)
                    }
                }

                Row2 {
                    label: qsTr("Text color")
                    iconName: "color"
                    enabled: root.model.ready

                    ComboBox {
                        labels: [qsTr("White"), qsTr("Yellow"), qsTr("Grey")]
                        currentIndex: root.model.subtitleColor
                        onActivated: index => root.model.setSubtitleColor(index)
                    }
                }

                Row2 {
                    label: qsTr("Background")
                    iconName: "highlight"
                    hint: qsTr("A dark box behind the text, for bright scenes")
                    enabled: root.model.ready

                    Toggle {
                        checked: root.model.subtitleBackground
                        onToggled: root.model.setSubtitleBackground(checked)
                    }
                }

                Row2 {
                    label: qsTr("Position")
                    iconName: "position"
                    hint: Math.round(subtitleRaise.value) === 0 ? qsTr("At the bottom")
                                                                : qsTr("Raised %1 %").arg(Math.round(subtitleRaise.value))
                    enabled: root.model.ready

                    // Saved as the size is: once a drag ends, or at once for a key press.
                    Slider {
                        id: subtitleRaise

                        width: 220
                        from: 0
                        to: root.model.subtitleMaxRaise
                        stepSize: 1
                        value: root.model.subtitleRaise
                        onMoved: {
                            if (!pressed)
                                root.model.setSubtitleRaise(Math.round(value))
                        }
                        onPressedChanged: {
                            if (!pressed && Math.round(value) !== root.model.subtitleRaise)
                                root.model.setSubtitleRaise(Math.round(value))
                        }
                    }
                }
            }

            Group {
                heading: qsTr("Downloads")
                icon: "downloads"

                Row2 {
                    label: qsTr("Download folder")
                    iconName: "folder"
                    hint: root.model.downloadFolder

                    Row {
                        spacing: 8

                        Button {
                            iconName: "changeFolder"
                            text: qsTr("Change")
                            onClicked: folderPicker.open()
                        }

                        Button {
                            iconName: "folder"
                            text: qsTr("Open")
                            onClicked: root.model.openDownloadFolder()
                        }
                    }
                }
            }

            Group {
                heading: qsTr("Discord")
                icon: "chat"

                Row2 {
                    label: qsTr("Show what I'm watching")
                    iconName: "chat"
                    hint: qsTr("Rich Presence in your Discord status. Only the title and poster are shared.")

                    Toggle {
                        checked: root.model.discordPresence
                        onToggled: root.model.setDiscordPresence(checked)
                    }
                }
            }

            Group {
                heading: qsTr("About")
                icon: "info"

                Row2 {
                    label: qsTr("Halo")
                    iconName: "info"
                    hint: {
                        const status = root.updateStatus()
                        return qsTr("Version %1").arg(root.model.version) + (status.length > 0 ? " · " + status : "")
                    }

                    Button {
                        objectName: "updateButton"
                        readonly property bool ready: root.updates !== null
                            && (root.updates.state === Updates.Ready || root.updates.state === Updates.RestartFailed)

                        visible: root.updates !== null && root.updates.state !== Updates.Unavailable
                        enabled: ready || root.updates.state === Updates.Idle || root.updates.state === Updates.UpToDate
                                 || root.updates.state === Updates.CheckFailed || root.updates.state === Updates.DownloadFailed
                        kind: ready ? Button.Kind.Accent : Button.Kind.Standard
                        iconName: ready ? "retry" : "sync"
                        text: ready ? qsTr("Restart to update") : qsTr("Check for updates")
                        onClicked: ready ? root.updates.restartToUpdate() : root.updates.checkNow()
                    }
                }

                Row2 {
                    label: qsTr("Website")
                    iconName: "globe"
                    hint: "halo.lastprojects.com"

                    Button {
                        iconName: "openInNewWindow"
                        text: qsTr("Open")
                        onClicked: Qt.openUrlExternally("https://halo.lastprojects.com")
                    }
                }

                Row2 {
                    label: qsTr("Help and contact")
                    iconName: "chat"
                    hint: qsTr("Guides for Halo, and %1 for questions").arg("info@lastprojects.com")

                    Row {
                        spacing: 8

                        Button {
                            iconName: "openInNewWindow"
                            text: qsTr("Guides")
                            onClicked: Qt.openUrlExternally("https://lastprojects.com/docs/halo")
                        }

                        Button {
                            iconName: "chat"
                            text: qsTr("Email")
                            onClicked: Qt.openUrlExternally("mailto:info@lastprojects.com")
                        }
                    }
                }

                Row2 {
                    visible: root.oldApp !== null && root.oldApp.present
                    label: qsTr("Halo %1 is still installed").arg(root.oldApp !== null ? root.oldApp.version : "")
                    iconName: "info"
                    hint: qsTr("The old app this version replaces. Removing it also deletes the videos it downloaded and its settings.")

                    Button {
                        kind: Button.Kind.Danger
                        iconName: "delete"
                        text: qsTr("Uninstall")
                        onClicked: root.oldApp.uninstall()
                    }
                }
            }
        }
    }
}
