#pragma once

#include <QSize>

namespace halo::app {

/// Home's layout at its medium step, which the default window is sized by
/// (in device-independent pixels, so the same at any scale): the navigation
/// rail (`HaloTheme.navWidth`), the content host's inset (`Shell.qml`), the
/// page's side gutter and a Continue watching card (`Breakpoints.qml`), and
/// the gap between cards (`Shelf.qml`). Kept in step with those by hand.
inline constexpr int kHomeNavWidth = 80;
inline constexpr int kHomeHostInset = 2;
inline constexpr int kHomeGutter = 30;
inline constexpr int kHomeContinueCardWidth = 300;
inline constexpr int kHomeCardGap = 20;

/// How many Continue watching cards a first start shows side by side.
inline constexpr int kDefaultContinueCards = 4;

/// The window's client size on a first start: the narrowest that shows
/// `kDefaultContinueCards` Continue watching cards, about 16:10.
inline constexpr QSize kDefaultWindowSize = [] {
    constexpr int width = kHomeNavWidth + kHomeHostInset + 2 * kHomeGutter +
                          kDefaultContinueCards * kHomeContinueCardWidth +
                          (kDefaultContinueCards - 1) * kHomeCardGap;
    return QSize(width, width * 10 / 16);
}();

/// The smallest window the app allows (as `AppWindow` enforces).
inline constexpr QSize kMinimumWindowSize{640, 400};

/// The client size to open with: `saved` (the size the person last resized
/// the window to) when it is not empty, else `kDefaultWindowSize`, shrunk to
/// fit `available` (the screen's work area) and never below
/// `kMinimumWindowSize`. An empty `available` (no screen known) fits nothing.
[[nodiscard]] QSize initialWindowSize(QSize saved, QSize available);

}  // namespace halo::app
