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
    /// Whether the picture has arrived. It stays true while a resized copy
    /// decodes, since the last one is still shown.
    readonly property bool loaded: picture.shown

    readonly property list<string> sources: [source, fallback].filter(url => url.length > 0)
    // Failures count against the sources they happened to: one item often
    // shows several titles in turn, and a new title starts from its own
    // picture, not from where the last one gave up.
    property int failures: 0
    readonly property string current: failures < sources.length
                                      ? Artwork.cardUrl(sources[failures]) : ""

    onSourcesChanged: failures = 0

    RoundedClip {
        anchors.fill: parent
        radius: root.radius

        Rectangle {
            anchors.fill: parent
            color: HaloTheme.palette.placeholderArtStart
        }

        Image {
            anchors.fill: parent
            visible: root.placeholder.length === 0
            source: HaloTheme.palette.placeholderStripe
            fillMode: Image.PreserveAspectCrop
        }

        Rectangle {
            anchors.fill: parent
            visible: root.placeholder.length > 0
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

        Image {
            id: picture

            /// A picture of `source` is on screen.
            property bool shown: false

            anchors.fill: parent
            source: root.current
            // A new size (the window crossing a breakpoint) decodes again;
            // the old picture stays up until the new one is ready.
            retainWhileLoading: true
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            scale: root.zoom
            Behavior on scale {
                NumberAnimation {
                    duration: 250
                }
            }
            // Decoded no larger than twice the frame, which covers any
            // screen scale without holding a full-size original.
            // Rounded up to 64 px steps: shelf cards stretch with the window,
            // and a resize should not decode every poster at every pixel.
            sourceSize.width: Math.max(64, Math.ceil(root.width * 2 / 64) * 64)
            onSourceChanged: shown = false
            onStatusChanged: {
                if (status === Image.Ready)
                    shown = true
                if (status === Image.Error)
                    root.failures += 1
            }
        }
    }
}
