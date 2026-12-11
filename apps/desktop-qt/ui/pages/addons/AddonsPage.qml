pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// Add-ons: the field to add one by its address, then two lists, your own and
// the server's for everyone, each row with the switch that shows its catalogs
// on Home and, on your own, the red button that removes it. The server's are
// managed on the server: only an admin switches their catalogs, and none is
// removed here. Your own copy of an add-on the server also installs for
// everyone is listed greyed: the server uses its copy.
Item {
    id: root

    required property SettingsModel model
    required property Breakpoints breakpoints
    required property var dialogs

    // Asked first: the address often carries the debrid key, and it is gone
    // from the account once removed.
    function askRemove(name, url, global) {
        dialogs.show({
            title: qsTr("Remove %1?").arg(name),
            body: qsTr("Halo stops using this add-on. To bring it back you need its address again."),
            primary: qsTr("Remove"),
            close: qsTr("Cancel"),
            destructive: true
        }, confirmed => {
            if (confirmed)
                model.removeAddon(url, global)
        })
    }

    // Opens the add-on's settings page in the browser, then asks for the link
    // it gives back. A failed save asks again with what was pasted and why.
    // The add-on's current address is never shown: it often carries a key.
    function configure(entry, pasted, error) {
        if (error.length === 0 && !model.configureAddon(entry.url))
            return
        dialogs.show({
            title: qsTr("Configure %1").arg(entry.name),
            body: error.length > 0 ? error
                                   : qsTr("Finish on the add-on's page in your browser, then paste the link it gives you here."),
            bodyIsError: error.length > 0,
            field: { placeholder: qsTr("Paste the new link"), text: pasted },
            primary: qsTr("Save"),
            close: qsTr("Cancel"),
            defaultButton: "primary"
        }, (confirmed, text) => {
            if (!confirmed)
                return
            root.changing = { entry: entry, pasted: text }
            model.replaceAddon(entry.url, text)
        })
    }

    // One column, capped and centred on a wide window; the header's title
    // starts where it does.
    readonly property real gutter: Math.max(breakpoints.gutter, (width - 860) / 2)
    readonly property real columnWidth: width - 2 * gutter
    property string addonError: ""
    /// The address being added. The field keeps it until the add succeeds:
    /// it often carries a key, and a failed add must not lose it.
    property string adding: ""
    /// The add-on being changed and the link pasted for it, until the save
    /// answers.
    property var changing: null

    Connections {
        target: root.model

        function onActionFinished(what, error) {
            if (what === "addonChange") {
                const change = root.changing
                root.changing = null
                if (error.length === 0)
                    return
                if (change) {
                    root.configure(change.entry, change.pasted, error)
                    return
                }
                root.dialogs.show({ title: qsTr("That didn't work"), body: error, close: qsTr("Close") },
                                  () => {})
                return
            }
            if (what !== "addons")
                return
            root.addonError = error
            if (error.length === 0 && root.adding.length > 0 && addonUrl.text === root.adding)
                addonUrl.text = ""
            root.adding = ""
        }
    }

    // One row on its own card: the add-on's logo on a tile (a glyph when it
    // has none, or it fails), its name and one short line under it, and the
    // row's controls on the right.
    component AddonRow: Item {
        id: row

        property string label
        property string hint
        property string iconName: "plugin"
        /// The add-on's own logo; empty for the glyph.
        property string logo: ""
        property bool hintIsError: false
        default property alias control: slot.data

        width: parent.width
        height: Math.max(68, text.height + 24, slot.height + 24)

        Rectangle {
            anchors.fill: parent
            radius: 6
            color: HaloTheme.palette.cardFill
            border.width: PixelAlign.grid.pixels(1)
            PixelAlign.enabled: true
            border.color: HaloTheme.palette.cardStroke
        }

        Rectangle {
            id: tile

            x: 14
            anchors.verticalCenter: parent.verticalCenter
            width: 40
            height: 40
            radius: 8
            color: HaloTheme.palette.subtleHover
            PixelAlign.enabled: true

            Image {
                id: logoImage

                anchors.fill: parent
                anchors.margins: 5
                visible: status === Image.Ready
                source: row.logo
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                // A logo is often a large square; decoded near its drawn size.
                sourceSize.width: 60
                sourceSize.height: 60
                smooth: true
                mipmap: true
            }

            Icon {
                anchors.centerIn: parent
                visible: !logoImage.visible
                name: row.iconName
                size: 18
                color: HaloTheme.palette.textSecondary
            }
        }

        Column {
            id: text

            anchors.left: parent.left
            anchors.leftMargin: 14 + 40 + 14
            anchors.right: slot.left
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2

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
                color: row.hintIsError ? HaloTheme.palette.critical : HaloTheme.palette.textSecondary
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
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

    // One list of add-ons under its heading, which also names the column of
    // switches at the right.
    component AddonList: Column {
        id: list

        property string title
        property var entries: []

        width: parent.width
        spacing: 8
        topPadding: 20
        visible: entries.length > 0

        Item {
            width: parent.width
            height: 32

            Label {
                id: listTitle

                anchors.left: parent.left
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 4
                text: list.title
                font.pixelSize: 14
                font.weight: Font.DemiBold
                PixelAlign.enabled: true
                PixelAlign.baseline: true
            }

            Label {
                anchors.right: parent.right
                // Over the switches, which end 16 in from the cards' edge.
                anchors.rightMargin: 16
                anchors.baseline: listTitle.baseline
                text: qsTr("Catalogs on Home")
                font.pixelSize: 13
                color: HaloTheme.palette.textTertiary
                PixelAlign.enabled: true
                PixelAlign.baseline: true
            }
        }

        Repeater {
            model: list.entries

            delegate: AddonRow {
                id: addonRow

                required property var modelData
                // The admin's add-ons are theirs to change; your own are yours.
                readonly property bool editable: !modelData.global || root.model.isAdmin

                label: modelData.name
                logo: modelData.logo
                // One short line: the version, and what is off about it.
                hint: [modelData.version.length > 0 ? "v" + modelData.version : "",
                       modelData.shadowed ? qsTr("Not in use: also installed for everyone") : "",
                       modelData.hidden && modelData.hasCatalogs ? qsTr("Catalogs hidden on Home") : ""]
                      .filter(part => part.length > 0).join(" · ")
                // Not used while the global copy is installed: greyed, and
                // nothing to change on it.
                opacity: modelData.shadowed ? 0.5 : 1

                // The switch comes last, so every switch on the page lines up
                // at the cards' edge; the remove button, where a row has one,
                // sits just before it.
                Row {
                    spacing: 12

                    // Your own add-ons with a settings page open it; the rest
                    // keep the button greyed, its tooltip saying why. A
                    // disabled button gets no hover, so the wrapper takes it.
                    Item {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 32
                        height: 32

                        HoverHandler {
                            id: configureHover
                        }

                        ToolTip {
                            visible: configureHover.hovered
                            text: addonRow.modelData.configurable ? qsTr("Configure")
                                                                  : addonRow.modelData.configureNote
                        }

                        IconButton {
                            anchors.fill: parent
                            controlSize: 32
                            iconName: "settings"
                            enabled: addonRow.modelData.configurable
                            // Greyed as a disabled button is: the icon button
                            // only greys its glyph on its own when it is red.
                            opacity: enabled ? 1 : 0.45
                            Accessible.name: qsTr("Configure %1").arg(addonRow.modelData.name)
                            Accessible.description: addonRow.modelData.configureNote
                            onClicked: root.configure(addonRow.modelData, "", "")
                        }
                    }

                    // Removing an add-on is destructive: red, with a trash can.
                    // Only your own: the server's add-ons are managed on the
                    // server, and the built-ins stay, as Halo needs them to
                    // browse at all.
                    IconButton {
                        anchors.verticalCenter: parent.verticalCenter
                        visible: !addonRow.modelData.global && !addonRow.modelData.builtIn
                        controlSize: 32
                        danger: true
                        iconName: "delete"
                        Accessible.name: qsTr("Remove add-on")
                        onClicked: root.askRemove(addonRow.modelData.name, addonRow.modelData.url,
                                                  addonRow.modelData.global)
                    }

                    // A row without catalogs keeps the switch's room empty.
                    Item {
                        width: catalogs.implicitWidth
                        height: 32

                        Toggle {
                            id: catalogs

                            anchors.verticalCenter: parent.verticalCenter
                            visible: addonRow.modelData.hasCatalogs
                            checked: !addonRow.modelData.hidden
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Show %1 catalogs on Home").arg(addonRow.modelData.name)
                            enabled: addonRow.editable
                            onToggled: root.model.setCatalogsHidden(addonRow.modelData.id, !checked, addonRow.modelData.global)
                        }
                    }
                }
            }
        }
    }

    SectionHeader {
        id: head

        width: parent.width
        title: qsTr("Add-ons")
        gutter: root.gutter
    }

    SmoothWheel {
        flickable: scroller
    }

    Flickable {
        id: scroller

        anchors.top: head.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        contentWidth: width
        contentHeight: page.height + 48
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        Column {
            id: page

            x: root.gutter
            width: root.columnWidth
            spacing: 8

            AddonRow {
                label: qsTr("Add an add-on")
                iconName: "add"
                hint: root.addonError.length > 0 ? root.addonError : qsTr("Paste its address; it ends in manifest.json")
                hintIsError: root.addonError.length > 0

                Row {
                    spacing: 8

                    TextField {
                        id: addonUrl

                        width: Math.min(300, Math.max(160, page.width - 420))
                        placeholderText: qsTr("https://example.com/manifest.json")
                        onAccepted: addButton.clicked()
                    }

                    Button {
                        id: addButton

                        kind: Button.Kind.Accent
                        text: qsTr("Add")
                        enabled: addonUrl.text.trim().length > 0
                        onClicked: {
                            root.addonError = ""
                            // Your own list only: the server's add-ons are
                            // managed on the server.
                            root.adding = addonUrl.text
                            root.model.addAddon(addonUrl.text, false)
                        }
                    }
                }
            }

            AddonList {
                title: qsTr("Yours")
                entries: root.model.addons.filter(entry => !entry.global)
            }

            AddonList {
                title: qsTr("For everyone")
                entries: root.model.addons.filter(entry => entry.global)
            }
        }
    }
}
