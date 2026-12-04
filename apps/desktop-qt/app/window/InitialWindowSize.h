#pragma once

#include <QSize>

namespace halo::app {

/// The window's client size on a first start, in device-independent pixels:
/// the owner's own window, measured at 125% scaling (1704 x 1158 physical).
inline constexpr QSize kDefaultWindowSize{1363, 926};

/// The smallest window the app allows (as `AppWindow` enforces).
inline constexpr QSize kMinimumWindowSize{640, 400};

/// The client size to open with: `saved` (the size the person last resized
/// the window to) when it is not empty, else `kDefaultWindowSize`, shrunk to
/// fit `available` (the screen's work area) and never below
/// `kMinimumWindowSize`. An empty `available` (no screen known) fits nothing.
[[nodiscard]] QSize initialWindowSize(QSize saved, QSize available);

}  // namespace halo::app
