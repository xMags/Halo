pragma ComponentBehavior: Bound

import QtQuick
import Halo.App
import Halo.Ui

// Every control and shared component with placeholder data, for checking
// them against the design in both themes. Not part of the shipped app's
// navigation: opened with `--gallery`.
Item {
    id: root

    required property Navigator navigator
    required property DialogHost dialogs
    required property ContextMenu contextMenu

    objectName: "gallery"

    readonly property Breakpoints breakpoints: Breakpoints {
        width: root.width
    }
    readonly property var sampleTitles: [
        { title: "The Long Way Round", meta: "2024 · ★ 7.9" },
        { title: "Harbour Lights", meta: "2019 · ★ 8.4" },
        { title: "Paper Moon Station", meta: "2021" },
        { title: "A Very Long Title That Does Not Fit On One Line", meta: "" },
        { title: "North", meta: "1998 · ★ 6.2" },
        { title: "Salt", meta: "2016 · ★ 7.0" },
        { title: "Glasshouse", meta: "2023 · ★ 6.8" },
        { title: "Winter Field", meta: "2011 · ★ 7.3" },
        { title: "Low Tide", meta: "2020" },
        { title: "The Orchard", meta: "2015 · ★ 8.1" },
        { title: "Signal", meta: "2022 · ★ 7.7" },
        { title: "Kiln", meta: "2018" }
    ]

    function openContextMenu(item) {
        const point = item.mapToItem(null, 0, item.height)
        root.contextMenu.openAt(point.x, point.y, [
            { label: "Play", icon: "play", action: null },
            { label: "Add to library", icon: "star", action: null },
            { separator: true },
            { label: "Remove from history", icon: "delete", danger: true, action: null }
        ], false)
    }

    /// Opens one of the page's overlays, for pictures of them: "menu",
    /// "context", "combo" or "dialog"; anything else closes them all.
    function showOverlay(name) {
        sortMenu.close()
        root.contextMenu.close()
        combo.closeList()
        root.dialogs.dismiss()
        flick.contentY = 0
        if (name === "menu")
            sortMenu.open()
        else if (name === "context")
            root.openContextMenu(menuButton)
        else if (name === "combo")
            combo.openList()
        else if (name === "dialog")
            dialogButton.clicked()
    }

    Flickable {
        id: flick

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
                    text: "Control gallery: " + root.navigator.section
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
                ComboBox {
                    id: combo

                    labels: ["Automatic", "English", "Hindi", "Japanese", "Spanish"]
                    onActivated: index => combo.currentIndex = index
                }
            }

            GallerySection {
                width: parent.width
                title: "Text fields"

                TextField { placeholderText: "Server address" }
                TextField { text: "halo.example.org" }
                TextField { controlHeight: 36; placeholderText: "Larger" }
                SearchBox {}
                SearchBox { large: true; text: "severance" }
            }

            GallerySection {
                width: parent.width
                title: "Menus and dialogs"

                Button {
                    id: menuButton

                    objectName: "menuButton"
                    text: "Sort"
                    iconName: "sort"
                    onClicked: sortMenu.opened ? sortMenu.close() : sortMenu.open()

                    Menu {
                        id: sortMenu

                        objectName: "sortMenu"

                        MenuItem { text: "Recently added"; checkable: true; checked: true; radio: true; onClicked: sortMenu.close() }
                        MenuItem { text: "Title"; checkable: true; radio: true; onClicked: sortMenu.close() }
                        MenuSeparator {}
                        MenuItem { text: "Open folder"; iconName: "folder"; onClicked: sortMenu.close() }
                        MenuItem { text: "Unavailable"; iconName: "lock"; enabled: false }
                        MenuItem { text: "Remove all"; iconName: "delete"; danger: true; onClicked: sortMenu.close() }
                    }
                }
                Button {
                    objectName: "contextButton"
                    text: "Right-click menu"
                    onClicked: root.openContextMenu(this)
                }
                Button {
                    id: dialogButton

                    objectName: "dialogButton"
                    text: "Confirm"
                    onClicked: root.dialogs.show({
                        title: "Sign out?",
                        body: "Downloads stay on this PC. You can sign in again at any time.",
                        primary: "Sign out",
                        close: "Cancel",
                        defaultButton: "close",
                        destructive: true
                    }, null)
                }
                Button {
                    text: "Message"
                    onClicked: root.dialogs.show({
                        title: "Nothing to play",
                        body: "No add-on returned a stream for this title.",
                        close: "Close",
                        defaultButton: "close"
                    }, null)
                }
            }

            GallerySection {
                width: parent.width
                title: "Info bar and skeletons"

                InfoBar {
                    width: Math.min(560, parent.width)
                    title: "Could not reach the server"
                    message: "Check the connection and try again."
                    closable: true

                    Button { text: "Retry" }
                }
                InfoBar {
                    width: 360
                    title: "Download failed"
                }
                Column {
                    spacing: 8

                    Skeleton { width: 132; height: 198; radius: 6 }
                    Skeleton { width: 103; height: 14 }
                    Skeleton { width: 55; height: 12 }
                }
                ProgressBar { width: 200 }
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
                title: "Quality medals"

                QualityMedal { plate: "4K"; tag: "DV"; finish: "gold"; size: QualityMedal.Size.Large }
                QualityMedal { plate: "4K"; tag: "HDR"; finish: "gold" }
                QualityMedal { plate: "1080p"; tag: "FHD"; finish: "silver" }
                QualityMedal { plate: "720p"; tag: "HD"; finish: "bronze" }
                QualityMedal { plate: "480p" }
                QualityMedal { plate: "4K"; tag: "HDR"; finish: "gold"; size: QualityMedal.Size.Small }
                QualityMedal { plate: "1080p"; tag: "FHD"; finish: "silver"; size: QualityMedal.Size.Small }
                QualityMedal { plate: "SD"; size: QualityMedal.Size.Small }
            }

            SectionHeader {
                width: parent.width
                gutter: 0
                title: "Section header"
                showBack: true

                SearchBox { width: 220 }
                Button { text: "Sort"; iconName: "sort" }
            }

            Shelf {
                id: sampleShelf

                width: parent.width
                title: "Popular movies"
                source: "CINEMETA"
                minimumCardWidth: root.breakpoints.posterWidth
                cardHeight: Math.round(cardWidth * 1.5) + 47
                // The sample titles, then two skeletons (the second badged).
                model: root.sampleTitles.length + 2

                action: LinkButton { text: "See all" }

                delegate: Item {
                    id: sample

                    required property int index
                    readonly property var title: index < root.sampleTitles.length ? root.sampleTitles[index] : null

                    width: sampleShelf.cardWidth
                    height: sampleShelf.cardHeight

                    PosterCard {
                        width: parent.width
                        visible: sample.title !== null
                        title: sample.title ? sample.title.title : ""
                        metaLine: sample.title ? sample.title.meta : ""
                        badge: sample.index === 1 ? "SERIES" : ""
                        placeholder: sample.index === 2 ? "movie" : (sample.index === 3 ? "series" : "")
                    }

                    PosterCardSkeleton {
                        width: parent.width
                        visible: sample.title === null
                        showBadge: sample.index > root.sampleTitles.length
                    }
                }
            }

            ScrollRow {
                width: Math.min(parent.width, 700)
                title: "Cast"
                note: "12"

                Repeater {
                    model: 12

                    ArtImage {
                        required property int index

                        width: 96
                        height: 128
                        radius: 12
                        placeholder: "person"
                    }
                }
            }

            Column {
                width: parent.width
                spacing: 12

                Kicker { text: "Fill-width grid, " + grid.columns + " columns" }

                FillGrid {
                    id: grid

                    width: parent.width
                    height: itemHeight + rowGap
                    interactive: false
                    minimumCellWidth: root.breakpoints.posterWidth
                    columnGap: 22
                    rowGap: 14
                    itemHeight: Math.round(itemWidth * 1.5) + 47
                    model: 24
                    delegate: PosterCard {
                        required property int index

                        width: grid.itemWidth
                        title: "Title " + (index + 1)
                        metaLine: String(2000 + index)
                    }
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
