import QtQuick
import Halo.App

// The sizes that step up with the width of the content column. Bind `width`
// to the content host's width, never the window's: the design measures the
// column the pages are laid out in.
QtObject {
    id: root

    /// Width of the content column.
    property real width: 0

    /// 0 below the medium breakpoint, 1 from it, 2 from the wide one.
    readonly property int step: width >= HaloTheme.breakpointWide
                                ? 2 : (width >= HaloTheme.breakpointMedium ? 1 : 0)

    readonly property int posterWidth: [132, 148, 168][step]
    /// Width of a continue-watching card.
    readonly property int continueWidth: [268, 300, 336][step]
    /// The page's side gutter.
    readonly property int gutter: [24, 30, 36][step]
    readonly property int heroHeight: [344, 400, 470][step]
    readonly property int heroTitleSize: [36, 40, 46][step]
}
