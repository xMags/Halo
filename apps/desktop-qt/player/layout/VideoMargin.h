#pragma once

#include <algorithm>

namespace halo::player {

/// Height of the app-drawn title bar, in device-independent pixels.
inline constexpr double kTitleBarHeight = 32.0;

/// mpv's `video-margin-ratio-top` for a video area `heightPixels` physical
/// pixels tall. mpv paints the whole host window, so windowed playback keeps
/// the picture clear of the title bar drawn above it; fullscreen has none.
[[nodiscard]] constexpr double topMarginRatio(bool reserveTitleBar, int heightPixels,
                                              double devicePixelRatio) noexcept {
    if (!reserveTitleBar || heightPixels <= 0) {
        return 0.0;
    }
    return std::min(1.0, kTitleBarHeight * devicePixelRatio / heightPixels);
}

}  // namespace halo::player
