import QtQuick
import Halo.App
import Halo.Ui

// A piece of artwork in a rounded frame: the picture from `source`, then
// from `fallback` when that is missing or fails, then the placeholder.
//
// Add-ons hand out poster links that are dead often enough to matter, so a
// failed picture is dropped and what is underneath shows: the striped fill
// with `label` printed on it, or, with `placeholder` set to "movie",
// "series" or "person", a soft surface with one faint glyph and no label.
Item {
    id: root

    property string source: ""
    /// Tried when `source` is missing or fails, before the placeholder.
    property string fallback: ""
    /// Printed on the striped placeholder when there is no picture.
    property string label: ""
    /// "" for the striped placeholder, else "movie", "series" or "person".
    property string placeholder: ""
    property real radius: 8
    /// The picture's scale inside its frame, for a hover zoom (1.04).
    property real zoom: 1
    /// Drawn larger or smaller than its own pixels (a hover zoom around it):
    /// filtered then. At rest the picture is exactly the frame's pixels
    /// (`image://art`), and taking the nearest pixel keeps it exact even
    /// where Qt places the frame a fraction of a pixel off, which filtering
    /// would turn into blur.
    property bool scaled: false
    /// Drawn at an angle (a fanned poster), where no pixel of the picture
    /// can land on one of the screen's: it is fetched at twice the frame's
    /// pixels and filtered down, which keeps its detail, and all four sides
    /// are smoothed, not only the corners, so its edges do not step.
    property bool tilted: false
    /// The picture is drawn by `shaders/rounded_picture.frag`, straight from
    /// its own pixels; elsewhere (no shader compiler in the build) it is
    /// rounded through `RoundedClip`'s layer, which samples it a second time.
    readonly property bool exactCorners: Qt.platform.os === "windows"
    /// Whether the picture has arrived. It stays true while a resized copy
    /// decodes, since the last one is still shown.
    readonly property bool loaded: picture.shown
    /// The picture is not decided yet (a continue card still waiting for its
    /// episode's still): a skeleton shows, and nothing is fetched.
    property bool waiting: false
    /// The picture fades in as it arrives. A shelf that fades its cards in
    /// as a whole turns this off until then, so a picture arriving just
    /// before the reveal is not still half faded when it shows.
    property bool fadeIn: true
    /// Fetching: a skeleton shows in place of the placeholder.
    readonly property bool loading: !waiting && !loaded && current.length > 0
    /// Done either way: the picture is in, or there is none to show and the
    /// placeholder stays. What a shelf waits for before it reveals its cards.
    readonly property bool settled: built && !waiting && (loaded || current.length === 0) && width > 0
    // Set once every binding has its value: while the item is being built,
    // `current` passes through empty, which would read as settled.
    property bool built: false
    Component.onCompleted: built = true

    readonly property real pixelRatio: PixelAlign.grid.ratio
    /// The frame in device pixels: what the picture is fetched for, and cut
    /// and averaged to (`image://art`), so it lands on the screen one to one.
    readonly property int deviceWidth: Math.max(1, Math.round(width * pixelRatio))
    readonly property int deviceHeight: Math.max(1, Math.round(height * pixelRatio))
    /// The size the picture is fetched at: the frame's pixels, or twice
    /// them when `tilted`.
    readonly property int fetchWidth: tilted ? deviceWidth * 2 : deviceWidth
    readonly property int fetchHeight: tilted ? deviceHeight * 2 : deviceHeight
    // What lies under the picture is drawn through `RoundedClip`'s layer,
    // whose edge is cut hard once it is turned; a tilted frame drops it
    // when its picture has fully arrived, so only the smoothed edge shows.
    readonly property bool underlayShown: !(tilted && exactCorners && picture.shown && picture.opacity >= 1)
    /// Each link as sized for the frame (`Artwork.cardUrl`), then as the
    /// add-on gave it, should the sized copy fail. Each link appears once:
    /// a source and its fallback often size to the same link (metahub's
    /// small and medium posters both size to small), and a failed link
    /// repeated would leave the picture on the same address, which never
    /// loads again, so it would never fail on to the placeholder.
    readonly property list<string> sources: {
        const links = []
        for (const url of [root.source, root.fallback]) {
            if (url.length === 0)
                continue
            for (const link of [Artwork.cardUrl(url, root.fetchWidth), url]) {
                if (!links.includes(link))
                    links.push(link)
            }
        }
        return links
    }
    // Failures count against the sources they happened to: one item often
    // shows several titles in turn, and a new title starts from its own
    // picture, not from where the last one gave up.
    property int failures: 0
    // Nothing is asked for before the frame has a size to ask for.
    readonly property string current: width > 0 && !waiting && failures < sources.length ? sources[failures] : ""

    onSourcesChanged: failures = 0

    RoundedClip {
        anchors.fill: parent
        radius: root.radius
        // On whole device pixels, as Windows lays out its own images: cards
        // that stretch to fill a row sit at fractional positions, and a
        // picture drawn between pixels blends each of its pixels into two.
        PixelAlign.enabled: true
        smooth: root.scaled || root.tilted || root.zoom !== 1

        Rectangle {
            anchors.fill: parent
            visible: root.underlayShown
            color: HaloTheme.palette.placeholderArtStart
        }

        Image {
            anchors.fill: parent
            visible: root.underlayShown && root.placeholder.length === 0
            source: HaloTheme.palette.placeholderStripe
            fillMode: Image.PreserveAspectCrop
        }

        Rectangle {
            anchors.fill: parent
            visible: root.underlayShown && root.placeholder.length > 0
            // A gradient stop is not an item, so it cannot find the theme by
            // itself: it reads this item's.
            gradient: Gradient {
                GradientStop {
                    position: 0
                    color: root.HaloTheme.palette.softPlaceholderStart
                }
                GradientStop {
                    position: 1
                    color: root.HaloTheme.palette.softPlaceholderEnd
                }
            }

            Icon {
                anchors.centerIn: parent
                name: root.placeholder === "series" ? "tv"
                                                    : (root.placeholder === "person" ? "person"
                                                                                     : "film")
                size: 30
                color: HaloTheme.palette.softPlaceholderGlyph
            }
        }

        AppText {
            anchors.fill: parent
            anchors.margins: 8
            visible: root.placeholder.length === 0 && root.current.length === 0
            text: root.label
            textFormat: Text.PlainText
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.Wrap
            elide: Text.ElideRight
            maximumLineCount: 6
            color: HaloTheme.palette.placeholderCaption
            font.family: HaloTheme.monoFamily
            font.pixelSize: 12
            font.bold: true
            lineHeight: 16
            lineHeightMode: Text.FixedHeight
        }

        // While the picture is on its way (or not yet decided): a pulsing
        // block, so a card never shows its "no picture" glyph first.
        Rectangle {
            anchors.fill: parent
            visible: opacity > 0
            opacity: root.waiting || root.loading ? 1 : 0
            color: HaloTheme.palette.placeholderArtStart

            Behavior on opacity {
                NumberAnimation {
                    duration: 180
                }
            }

            Skeleton {
                anchors.fill: parent
                radius: 0
            }
        }

        Image {
            id: picture

            /// The link whose picture last arrived, at whatever size.
            property string readyLink: ""
            /// A picture of the current link is on screen. A resized copy
            /// keeps it true (the last one stays up meanwhile), so a resize
            /// never fades the picture out.
            readonly property bool shown: readyLink.length > 0 && readyLink === root.current

            // With exact corners, only the texture the shader below draws.
            visible: !root.exactCorners

            anchors.fill: parent
            source: root.current.length > 0
                    ? "image://art/" + root.fetchWidth + "x" + root.fetchHeight + "/" + encodeURIComponent(root.current)
                    : ""
            // A new size (the window crossing a breakpoint) decodes again;
            // the old picture stays up until the new one is ready.
            retainWhileLoading: true
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            smooth: root.scaled || root.tilted || root.zoom !== 1
            scale: root.zoom
            // Fades in over the skeleton rather than popping.
            opacity: shown ? 1 : 0
            Behavior on opacity {
                enabled: root.fadeIn
                NumberAnimation {
                    duration: 220
                    easing.type: Easing.OutCubic
                }
            }
            Behavior on scale {
                NumberAnimation {
                    duration: 250
                }
            }
            // Cut and averaged to the frame's device pixels by the provider
            // (the size rides in the address), so nothing is scaled again on
            // the way to the screen.
            onStatusChanged: {
                if (status === Image.Ready)
                    readyLink = root.current
                if (status === Image.Error)
                    root.failures += 1
            }
        }
    }

    // The picture with its corners rounded in one pass from its own pixels;
    // see `exactCorners`.
    ShaderEffect {
        anchors.fill: parent
        visible: root.exactCorners && picture.shown
        opacity: picture.opacity
        // On whole device pixels, as the frame below is.
        PixelAlign.enabled: true

        property variant source: picture
        property size frame: Qt.size(width, height)
        property real radius: root.radius
        property real pixelRatio: root.pixelRatio
        property real zoom: root.zoom
        /// Device pixels of soft edge along the straight sides: none for a
        /// frame on whole pixels, one for a tilted one.
        property real edge: root.tilted ? 1 : 0
        /// What `PreserveAspectCrop` would show of the picture, for the
        /// moment a picture of another size is still up (`retainWhileLoading`);
        /// all of it once the frame-sized one is in.
        property vector4d crop: {
            const pictureWidth = Math.max(1, picture.implicitWidth)
            const pictureHeight = Math.max(1, picture.implicitHeight)
            const frameAspect = Math.max(1, width) / Math.max(1, height)
            const pictureAspect = pictureWidth / pictureHeight
            if (pictureAspect > frameAspect) {
                const share = frameAspect / pictureAspect
                return Qt.vector4d((1 - share) / 2, 0, share, 1)
            }
            const share = pictureAspect / frameAspect
            return Qt.vector4d(0, (1 - share) / 2, 1, share)
        }

        fragmentShader: "qrc:/qt/qml/Halo/Ui/shaders/rounded_picture.frag.qsb"
    }
}
