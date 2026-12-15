import QtQuick

Text {
    /// The size asked for, in pixels: a size in points is 4/3 px (Qt counts
    /// 96 logical dots per inch).
    readonly property real requestedPixelSize: font.pixelSize > 0 ? font.pixelSize : font.pointSize * 4 / 3
    // Qt can list only Regular and Bold for these Windows family names.
    // The font's weight axis also supplies Medium and Semibold.
    function isWindowsVariableSegoe(family: string): bool {
        return Qt.platform.os === "windows"
            && (family === "Segoe UI Variable Display" || family === "Segoe UI Variable Text"
                || family === "Segoe UI Variable")
    }

    // Qt notifies the entire font when any field changes. Binding one field
    // to another would feed its own change back into the binding.
    function syncWeightAxis() {
        const weight = font.weight
        const axis = font.variableAxes.wght
        if (isWindowsVariableSegoe(font.family) && weight > Font.Normal && weight < Font.Bold) {
            if (axis !== weight)
                font.variableAxes = { "wght": weight }
        } else if (axis !== undefined) {
            font.variableAxes = {}
        }
    }
    onFontChanged: syncWeightAxis()
    Component.onCompleted: syncWeightAxis()

    renderType: {
        if (requestedPixelSize < 20) {
            // Native rasterization thickens the strokes of small JetBrains Mono badges on Windows.
            if (Qt.platform.os === "windows" && font.family === "JetBrains Mono" && font.weight >= Font.DemiBold)
                return Text.QtRendering
            return Text.NativeRendering
        }
        return font.weight >= Font.DemiBold && isWindowsVariableSegoe(font.family)
               ? Text.NativeRendering : Text.CurveRendering
    }
    // A non-normal style selects grayscale antialiasing in Qt's native
    // renderer, in place of ClearType's coloured edges (Windows). Elsewhere
    // the text keeps the desktop's own antialiasing, as text fields do: on a
    // desktop set to subpixel the style would leave this text softer than
    // theirs.
    style: Qt.platform.os === "windows" ? Text.Raised : Text.Normal
    styleColor: "transparent"
    font.hintingPreference: Font.PreferVerticalHinting
}
