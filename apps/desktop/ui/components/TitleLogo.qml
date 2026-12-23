pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import Halo.App

// A title's logo art, as large as fits in `maxWidth` by `maxHeight`, drawn
// as `treatment` says (`HeroLogoJudge`): `original` as drawn, with a soft
// shadow under it when `shadow` is set; `inked`, its shape in `ink`; nothing
// for `pending` and `name`, where the caller shows the name instead.
//
// The picture is fetched at exactly the device pixels it covers
// (`image://art`) and drawn from them one to one, so its edges stay as crisp
// as text beside it. Scaling it on the GPU, or drawing it through a layer,
// would sample it between pixels at a fractional screen scale.
Item {
    id: root

    property string source: ""
    property string treatment: "original"
    property real maxWidth: 380
    property real maxHeight: 120
    property color ink: "black"
    /// The logo lies on a dark ground: a black one, which would vanish there,
    /// is drawn in `ink` as it loads.
    property bool darkGround: false
    property bool shadow: false
    /// Drawn larger or smaller than its own pixels (a hover zoom around it):
    /// filtered then, as `ArtImage` is.
    property bool scaled: false

    readonly property bool pending: treatment === "pending"
    /// The logo has a size and is drawn: the caller shows no name.
    readonly property bool drawn: probe.status === Image.Ready && !pending && treatment !== "name"
    /// How it will look is decided and in: the drawn logo has arrived at its
    /// own pixels, or the caller is to show the name (no logo, one that
    /// failed, or the `name` treatment). Until then the caller shows neither,
    /// so the name never stands in for a logo that is still on its way.
    readonly property bool settled: {
        if (pending)
            return false
        if (treatment === "name" || source.length === 0 || probe.status === Image.Error)
            return true
        return probe.status === Image.Ready
                && (picture.status === Image.Ready || picture.status === Image.Error)
    }

    /// Drawn by `shaders/inked_picture.frag` where shaders are built
    /// (`Artwork.exact`); elsewhere the ink is masked through a layer.
    readonly property bool exactInk: Artwork.exact
    readonly property real pixelRatio: PixelAlign.grid.ratio
    readonly property real fit: Math.min(maxWidth / Math.max(1, probe.implicitWidth),
                                         maxHeight / Math.max(1, probe.implicitHeight))
    readonly property int deviceWidth: Math.max(1, Math.round(probe.implicitWidth * fit * pixelRatio))
    readonly property int deviceHeight: Math.max(1, Math.round(probe.implicitHeight * fit * pixelRatio))
    readonly property string inkOption: darkGround ? ",ink" + ink.toString().slice(1) : ""

    implicitWidth: drawn ? deviceWidth / pixelRatio : 0
    implicitHeight: drawn ? deviceHeight / pixelRatio : 0

    // The logo as the add-on gave it: its shape for the layout, and the
    // source of the shadow, which is soft anyway.
    Image {
        id: probe

        width: root.width
        height: root.height
        visible: false
        source: root.source
        asynchronous: true
        mipmap: true
    }

    MultiEffect {
        anchors.fill: parent
        visible: root.drawn && root.shadow && root.treatment !== "inked"
        source: probe
        shadowEnabled: true
        shadowColor: Qt.rgba(0, 0, 0, 0.5)
        shadowVerticalOffset: 4
        shadowBlur: 1
        blurMax: 24
    }

    // The logo at its own device pixels.
    Image {
        id: picture

        anchors.fill: parent
        PixelAlign.enabled: true
        visible: root.drawn && root.treatment !== "inked" && status === Image.Ready
        source: root.drawn ? "image://art/" + root.deviceWidth + "x" + root.deviceHeight + root.inkOption
                             + "/" + encodeURIComponent(root.source)
                           : ""
        asynchronous: true
        retainWhileLoading: true
        smooth: root.scaled
    }

    ShaderEffect {
        anchors.fill: parent
        PixelAlign.enabled: true
        visible: root.exactInk && root.drawn && root.treatment === "inked" && picture.status === Image.Ready

        property variant source: picture
        property color ink: root.ink

        fragmentShader: "qrc:/qt/qml/Halo/Ui/shaders/inked_picture.frag.qsb"
    }

    // Without the shader: the ink, masked by the logo through a layer.
    Loader {
        anchors.fill: parent
        active: !root.exactInk && root.drawn && root.treatment === "inked"

        sourceComponent: Item {
            Rectangle {
                id: inkFill

                anchors.fill: parent
                visible: false
                layer.enabled: true
                color: root.ink
            }

            ShaderEffectSource {
                id: shape

                anchors.fill: parent
                visible: false
                sourceItem: picture
                hideSource: false
            }

            MultiEffect {
                anchors.fill: parent
                source: inkFill
                maskEnabled: true
                maskSource: shape
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1
            }
        }
    }
}
