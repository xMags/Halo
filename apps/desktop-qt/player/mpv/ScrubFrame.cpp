#include "mpv/ScrubFrame.h"

#include <algorithm>

namespace halo::mpv {

ScrubFrame convertBgrFrame(std::span<const unsigned char> source, int width, int height,
                           qsizetype stride) {
    const bool sane = width >= 1 && width <= kScrubMaxSourceDimension && height >= 1 &&
                      height <= kScrubMaxSourceDimension &&
                      stride >= static_cast<qsizetype>(width) * 4;
    if (!sane) {
        return {};
    }
    // The last row may be unpadded, so only the pixels of it must exist.
    const qsizetype needed = stride * (height - 1) + static_cast<qsizetype>(width) * 4;
    if (static_cast<qsizetype>(source.size()) < needed) {
        return {};
    }

    const int factor = std::max(1, width / kScrubPreviewWidth);
    const int outWidth = width / factor;
    const int outHeight = height / factor;
    if (outHeight < 1) {
        return {};
    }
    const unsigned samples = static_cast<unsigned>(factor) * static_cast<unsigned>(factor);

    ScrubFrame frame;
    frame.width = outWidth;
    frame.height = outHeight;
    frame.rgba.resize(static_cast<qsizetype>(outWidth) * outHeight * 4);
    auto* out = reinterpret_cast<unsigned char*>(frame.rgba.data());
    for (int y = 0; y < outHeight; ++y) {
        for (int x = 0; x < outWidth; ++x) {
            unsigned blue = 0;
            unsigned green = 0;
            unsigned red = 0;
            for (int dy = 0; dy < factor; ++dy) {
                const qsizetype row = static_cast<qsizetype>(y * factor + dy) * stride;
                for (int dx = 0; dx < factor; ++dx) {
                    const qsizetype pixel = row + static_cast<qsizetype>(x * factor + dx) * 4;
                    blue += source[static_cast<size_t>(pixel)];
                    green += source[static_cast<size_t>(pixel) + 1];
                    red += source[static_cast<size_t>(pixel) + 2];
                }
            }
            *out++ = static_cast<unsigned char>(red / samples);
            *out++ = static_cast<unsigned char>(green / samples);
            *out++ = static_cast<unsigned char>(blue / samples);
            *out++ = 255;
        }
    }
    return frame;
}

}  // namespace halo::mpv
