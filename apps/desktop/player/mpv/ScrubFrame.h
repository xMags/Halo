#pragma once

#include <QByteArray>
#include <QtGlobal>

#include <span>

namespace halo::mpv {

/// One decoded preview picture: opaque RGBA, four bytes a pixel, no padding.
struct ScrubFrame {
    int width = 0;
    int height = 0;
    QByteArray rgba;

    [[nodiscard]] bool valid() const noexcept { return width > 0 && height > 0; }
};

/// Frames are scaled to about this width for the hover card.
inline constexpr int kScrubPreviewWidth = 320;
/// A frame wider or taller than this is refused rather than allocated.
inline constexpr int kScrubMaxSourceDimension = 8192;

/// Converts an mpv `screenshot-raw` bitmap (BGR0 or BGRA rows of `stride`
/// bytes) to opaque RGBA, averaging whole blocks down to about
/// `kScrubPreviewWidth` when the frame arrived wider. The fourth source byte
/// of BGR0 is undefined, so alpha is asserted, not copied. Returns an invalid
/// frame when the dimensions, stride or data length do not add up.
[[nodiscard]] ScrubFrame convertBgrFrame(std::span<const unsigned char> source, int width,
                                         int height, qsizetype stride);

}  // namespace halo::mpv
