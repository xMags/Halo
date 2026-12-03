pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// Every control and shared component with placeholder data, for checking
// them against the design in both themes. Not part of the shipped app's
// navigation: opened with `--gallery`.
Rectangle {
    id: root

    color: HaloTheme.palette.window

    Flickable {
        objectName: "galleryFlick"
        anchors.fill: parent
        contentWidth: width
        contentHeight: column.implicitHeight + 48
        clip: true

        Column {
            id: column

            x: 24
            y: 24
            width: parent.width - 48
            spacing: 28

            Row {
                spacing: 16

                HaloMark {
                    anchors.verticalCenter: parent.verticalCenter
                    size: 32
                }

                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Control gallery"
                    font.family: HaloTheme.displayFamily
                    font.pixelSize: 28
                    font.weight: Font.DemiBold
                }

                Segmented {
                    objectName: "themeChoice"
                    anchors.verticalCenter: parent.verticalCenter
                    labels: ["System", "Light", "Dark"]
                    currentIndex: HaloTheme.context ? HaloTheme.context.choice : 0
                    onActivated: index => {
                        if (HaloTheme.context)
                            HaloTheme.context.choice = index
                    }
                }
            }

            GallerySection {
                width: parent.width
                title: "Buttons"

                Button { text: "Standard" }
                Button { text: "Accent"; kind: Button.Kind.Accent }
                Button { text: "Outline"; kind: Button.Kind.OutlineAccent }
                Button { text: "Remove"; kind: Button.Kind.Danger }
                Button { text: "Delete"; kind: Button.Kind.DangerFill }
                Button { text: "Subtle"; kind: Button.Kind.Subtle; iconName: "filter" }
                Button { text: "Clear"; kind: Button.Kind.SubtleDanger; iconName: "delete" }
                Button { text: "Play"; kind: Button.Kind.Accent; iconName: "playSolid"; controlHeight: 36 }
                Button { text: "Small"; controlHeight: 28 }
                LinkButton { text: "See all" }
            }

            GallerySection {
                width: parent.width
                title: "Buttons, disabled"

                Button { text: "Standard"; enabled: false }
                Button { text: "Accent"; kind: Button.Kind.Accent; enabled: false }
                Button { text: "Outline"; kind: Button.Kind.OutlineAccent; enabled: false }
                Button { text: "Remove"; kind: Button.Kind.Danger; enabled: false }
            }

            GallerySection {
                width: parent.width
                title: "Icon buttons"

                IconButton { iconName: "more" }
                IconButton { iconName: "retry"; controlSize: 28 }
                IconButton { iconName: "folder"; controlSize: 36 }
                IconButton { iconName: "close"; bare: true }
                IconButton { iconName: "delete"; danger: true }
                IconButton { iconName: "delete"; danger: true; enabled: false }
                IconButton { iconName: "close"; bare: true; enabled: false }
            }

            GallerySection {
                width: parent.width
                title: "Toggle and slider"

                Toggle {}
                Toggle { checked: true }
                Toggle { enabled: false }
                Toggle { checked: true; enabled: false }
                Slider { width: 240; value: 0.4 }
            }

            GallerySection {
                width: parent.width
                title: "Text fields"

                TextField { placeholderText: "Server address" }
                TextField { text: "halo.example.org" }
                TextField { controlHeight: 36; placeholderText: "Larger" }
            }

            GallerySection {
                width: parent.width
                title: "Segmented and selector bar"

                Segmented {
                    id: tray

                    labels: ["All", "Movies", "Series"]
                    counts: ["12", "7", "5"]
                    onActivated: index => tray.currentIndex = index
                }
                Segmented {
                    id: compactTray

                    compact: true
                    labels: ["Inter", "Source Serif"]
                    onActivated: index => compactTray.currentIndex = index
                }
                Segmented {
                    id: pillTray

                    pills: true
                    labels: ["Everything", "Downloading", "Finished"]
                    onActivated: index => pillTray.currentIndex = index
                }
                SelectorBar {
                    id: selector

                    labels: ["Overview", "Episodes", "Cast"]
                    onActivated: index => selector.currentIndex = index
                }
            }

            GallerySection {
                width: parent.width
                title: "Progress"

                ProgressRing {}
                ProgressRing { size: 20 }
                Spinner {}
            }

            GallerySection {
                width: parent.width
                title: "Type"

                Label { text: "Body 15" }
                Label { text: "Secondary"; color: HaloTheme.palette.textSecondary }
                Label { text: "Tertiary"; color: HaloTheme.palette.textTertiary }
                MonoLabel { text: "2024 · 2h 14m · 7.9" }
                Kicker { text: "Continue watching"; accent: true }
            }

            GallerySection {
                width: parent.width
                title: "Icons"

                Repeater {
                    model: ["menu", "home", "search", "library", "downloads", "settings", "play",
                        "close", "chevronDown", "copy", "warning", "back", "pause", "retry",
                        "folder", "delete", "more", "switchSource", "star", "starFilled", "check",
                        "clock", "grip", "lock", "info", "undo", "video", "globe", "sort", "film",
                        "tv", "person", "link", "filter", "plugin", "networkOff", "add", "theme",
                        "captions", "signOut", "sync", "audio", "queue"]

                    Icon {
                        required property string modelData

                        name: modelData
                        size: 20
                    }
                }
            }
        }
    }
}
