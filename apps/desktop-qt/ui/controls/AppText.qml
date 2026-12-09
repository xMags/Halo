import QtQuick

Text {
    /// The size asked for, in pixels: a size in points is 4/3 px (Qt counts
    /// 96 logical dots per inch).
    readonly property real requestedPixelSize: font.pixelSize > 0 ? font.pixelSize : font.pointSize * 4 / 3
    // Qt can list only Regular and Bold for these Windows family names and
    // resolve a semibold request to Bold. The variable font itself has the
    // intermediate weights. Setting just wght preserves the family's optical size.
    function usesWindowsSegoeBold(family: string, weight: int): bool {
        return Qt.platform.os === "windows" && weight >= Font.DemiBold
            && (family === "Segoe UI Variable Display" || family === "Segoe UI Variable Text"
                || family === "Segoe UI Variable")
    }

    // Qt notifies the entire font when any field changes. Binding one field
    // to another would feed its own change back into the binding.
    function syncWeightAxis() {
        const weight = font.weight
        const axis = font.variableAxes.wght
        if (usesWindowsSegoeBold(font.family, weight) && weight < Font.Bold) {
            if (axis !== weight)
                font.variableAxes = { "wght": weight }
        } else if (axis !== undefined) {
            font.variableAxes = {}
        }
    }
    onFontChanged: syncWeightAxis()
    Component.onCompleted: syncWeightAxis()

    renderType: requestedPixelSize < 20 || usesWindowsSegoeBold(font.family, font.weight)
                ? Text.NativeRendering : Text.CurveRendering
    // A non-normal style selects grayscale antialiasing in Qt's native renderer.
    style: Text.Raised
    styleColor: "transparent"
    font.hintingPreference: Font.PreferVerticalHinting
}
