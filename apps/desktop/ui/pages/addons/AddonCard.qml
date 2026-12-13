import QtQuick
import QtQuick.Effects
import QtQuick.Templates as T
import Halo.App
import Halo.Ui

// One add-on on its card: its logo large on its plate, its name and version,
// one line about it, the chips for what it adds, and its controls along the
// bottom. The card opens the add-on's page.
//
// Your own add-on has the switch that shows its catalogs on Home (when it
// has catalogs), Configure (when it has a settings page) and Uninstall
// (unless it is built in). One installed for everyone is set up on the
// server: only an admin's switch moves, and nothing else is offered.
T.AbstractButton {
    id: control

    /// One entry of `SettingsModel.addons`.
    required property var entry
    /// The admin of this server may switch the catalogs of add-ons for everyone.
    property bool admin: false

    readonly property bool own: !control.entry.global
    readonly property bool lit: ScrollHover.lit

    signal configureRequested()
    signal uninstallRequested()
    signal homeToggled(bool shown)

    implicitHeight: 148
    hoverEnabled: true
    ScrollHover.inside: hovered
    focusPolicy: Qt.StrongFocus
    Accessible.name: control.entry.name
    // Not in use while the copy for everyone is: greyed.
    opacity: control.entry.shadowed ? 0.55 : 1

    background: Item {
        transform: Translate {
            y: control.lit ? -2 : 0

            Behavior on y {
                NumberAnimation {
                    duration: 170
                    easing.type: Easing.OutQuad
                }
            }
        }

        // The hovered card's shadow, low and soft.
        Rectangle {
            x: 10
            y: 14
            width: parent.width - 20
            height: parent.height - 14
            radius: 16
            color: HaloTheme.palette.cardHoverShadow
            opacity: control.lit ? 1 : 0
            layer.enabled: control.lit
            layer.effect: MultiEffect {
                autoPaddingEnabled: true
                blurEnabled: true
                blur: 1
                blurMax: 24
            }

            Behavior on opacity {
                NumberAnimation {
                    duration: 170
                }
            }
        }

        Rectangle {
            anchors.fill: parent
            radius: 16
            color: HaloTheme.palette.cardFill
            border.width: PixelAlign.grid.pixels(1)
            border.color: control.lit ? HaloTheme.palette.cardHoverStroke : HaloTheme.palette.cardStroke
            PixelAlign.enabled: true

            Behavior on border.color {
                ColorAnimation {
                    duration: 170
                }
            }
        }

        FocusRing {
            anchors.fill: parent
            controlRadius: 16
            visible: control.visualFocus
        }
    }

    contentItem: Item {
        transform: Translate {
            y: control.lit ? -2 : 0

            Behavior on y {
                NumberAnimation {
                    duration: 170
                    easing.type: Easing.OutQuad
                }
            }
        }

        AddonLogo {
            id: plate

            x: 18
            y: 18
            width: 92
            height: 92
            source: control.entry.logo
        }

        Item {
            id: body

            anchors.left: plate.right
            anchors.leftMargin: 18
            anchors.right: parent.right
            anchors.rightMargin: 18
            anchors.top: parent.top
            anchors.topMargin: 16
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 16

            Row {
                id: title

                width: parent.width
                spacing: 8

                Label {
                    id: nameText

                    width: Math.min(implicitWidth, title.width - (versionText.visible ? versionText.implicitWidth + 8 : 0))
                    text: control.entry.name
                    font.pixelSize: 17
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }

                Label {
                    id: versionText

                    anchors.baseline: nameText.baseline
                    visible: control.entry.version.length > 0
                    text: "v" + control.entry.version
                    font.family: HaloTheme.monoFamily
                    font.pixelSize: 11
                    color: HaloTheme.palette.textTertiary
                }
            }

            Label {
                id: subText

                anchors.top: title.bottom
                anchors.topMargin: 1
                width: parent.width
                text: {
                    const entry = control.entry
                    if (entry.shadowed)
                        return qsTr("Not in use: also installed for everyone")
                    if (entry.builtIn)
                        return qsTr("Built in")
                    if (entry.catalogCount > 0)
                        return qsTr("%n catalog(s)", "", entry.catalogCount)
                    return entry.forLine
                }
                font.pixelSize: 12
                color: HaloTheme.palette.textSecondary
                elide: Text.ElideRight
            }

            AddonKinds {
                anchors.top: subText.bottom
                anchors.topMargin: 9
                width: parent.width
                height: 22
                clip: true
                kinds: control.entry.kinds
            }

            // The controls, along the bottom.
            Item {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 32

                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8
                    visible: control.entry.hasCatalogs

                    Toggle {
                        id: home

                        anchors.verticalCenter: parent.verticalCenter
                        checked: !control.entry.hidden
                        enabled: control.own || control.admin
                        Accessible.name: qsTr("Show %1 on Home").arg(control.entry.name)
                        onToggled: control.homeToggled(checked)
                    }

                    Label {
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("On Home")
                        font.pixelSize: 12
                        color: HaloTheme.palette.textSecondary
                    }
                }

                Row {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6

                    Button {
                        visible: control.own && control.entry.configurable
                        controlHeight: 28
                        iconName: "settings"
                        text: qsTr("Configure")
                        Accessible.name: qsTr("Configure %1").arg(control.entry.name)
                        onClicked: control.configureRequested()
                    }

                    Button {
                        visible: control.own && !control.entry.builtIn
                        controlHeight: 28
                        kind: Button.Kind.Danger
                        iconName: "delete"
                        text: qsTr("Uninstall")
                        Accessible.name: qsTr("Uninstall %1").arg(control.entry.name)
                        onClicked: control.uninstallRequested()
                    }

                    Row {
                        visible: !control.own
                        spacing: 6

                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: "lock"
                            size: 13
                            color: HaloTheme.palette.textSecondary
                        }

                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Set up on the server")
                            font.pixelSize: 12
                            color: HaloTheme.palette.textSecondary
                        }
                    }
                }
            }
        }
    }
}
