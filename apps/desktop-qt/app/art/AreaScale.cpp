#include "art/AreaScale.h"

#include <QRect>

#include <algorithm>
#include <cmath>
#include <vector>

namespace halo::app {

namespace {

/// One source pixel's share of an output pixel.
struct Tap {
    int index = 0;
    float weight = 0.0F;
};

/// For each of `out` output pixels along an axis of `in` source pixels: the
/// source pixels it covers and their weights, which sum to one.
std::vector<std::vector<Tap>> tapsFor(int in, int out) {
    std::vector<std::vector<Tap>> taps(static_cast<std::size_t>(out));
    const double step = static_cast<double>(in) / out;
    for (int o = 0; o < out; ++o) {
        const double begin = o * step;
        const double end = std::min(static_cast<double>(in), begin + step);
        const int first = static_cast<int>(std::floor(begin));
        const int last = std::min(in - 1, static_cast<int>(std::ceil(end)) - 1);
        auto& list = taps[static_cast<std::size_t>(o)];
        for (int i = first; i <= last; ++i) {
            const double covered = std::min(end, i + 1.0) - std::max(begin, static_cast<double>(i));
            if (covered > 0.0) {
                list.push_back(Tap{i, static_cast<float>(covered / step)});
            }
        }
    }
    return taps;
}

/// Averages along x, then along y, through a float buffer.
QImage shrink(const QImage& source, QSize target) {
    const int inW = source.width();
    const int inH = source.height();
    const int outW = target.width();
    const int outH = target.height();
    const auto xTaps = tapsFor(inW, outW);
    const auto yTaps = tapsFor(inH, outH);

    // Rows of the source, already averaged across.
    std::vector<float> across(static_cast<std::size_t>(inH) * outW * 4);
    for (int y = 0; y < inH; ++y) {
        const auto* line = reinterpret_cast<const QRgb*>(source.constScanLine(y));  // NOLINT: QImage scan lines are QRgb arrays in this format
        float* row = across.data() + static_cast<std::size_t>(y) * outW * 4;
        for (int x = 0; x < outW; ++x) {
            float a = 0.0F, r = 0.0F, g = 0.0F, b = 0.0F;
            for (const Tap& tap : xTaps[static_cast<std::size_t>(x)]) {
                const QRgb pixel = line[tap.index];
                a += tap.weight * static_cast<float>(qAlpha(pixel));
                r += tap.weight * static_cast<float>(qRed(pixel));
                g += tap.weight * static_cast<float>(qGreen(pixel));
                b += tap.weight * static_cast<float>(qBlue(pixel));
            }
            float* out = row + static_cast<std::size_t>(x) * 4;
            out[0] = a;
            out[1] = r;
            out[2] = g;
            out[3] = b;
        }
    }

    QImage result(target, QImage::Format_ARGB32_Premultiplied);
    const auto channel = [](float value) {
        return static_cast<int>(std::clamp(std::lround(value), 0L, 255L));
    };
    for (int y = 0; y < outH; ++y) {
        auto* line = reinterpret_cast<QRgb*>(result.scanLine(y));  // NOLINT: as above
        for (int x = 0; x < outW; ++x) {
            float a = 0.0F, r = 0.0F, g = 0.0F, b = 0.0F;
            for (const Tap& tap : yTaps[static_cast<std::size_t>(y)]) {
                const float* in = across.data() +
                                  (static_cast<std::size_t>(tap.index) * outW + x) * 4;
                a += tap.weight * in[0];
                r += tap.weight * in[1];
                g += tap.weight * in[2];
                b += tap.weight * in[3];
            }
            const int alpha = channel(a);
            // Premultiplied: no colour channel may exceed its alpha.
            line[x] = qRgba(std::min(channel(r), alpha), std::min(channel(g), alpha),
                            std::min(channel(b), alpha), alpha);
        }
    }
    return result;
}

}  // namespace

QImage areaScale(const QImage& source, QSize target) {
    if (source.isNull() || target.isEmpty()) {
        return {};
    }
    QImage image = source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    // A dimension that grows: Qt's smooth scaling for that one, first.
    const QSize grown(std::max(image.width(), target.width()),
                      std::max(image.height(), target.height()));
    if (grown != image.size()) {
        image = image.scaled(grown, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                    .convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }
    if (image.size() == target) {
        return image;
    }
    return shrink(image, target);
}

QRect coverCrop(QSize source, QSize target, double alignY) {
    if (source.isEmpty() || target.isEmpty()) {
        return {};
    }
    // Compare source.w / source.h against target.w / target.h without division.
    const qint64 left = static_cast<qint64>(source.width()) * target.height();
    const qint64 right = static_cast<qint64>(target.width()) * source.height();
    if (left > right) {
        // Wider than the frame: cut the sides.
        const int width = static_cast<int>(std::lround(static_cast<double>(right) / target.height()));
        return {(source.width() - width) / 2, 0, std::max(1, width), source.height()};
    }
    const int height = static_cast<int>(std::lround(static_cast<double>(source.width()) * target.height() /
                                                    target.width()));
    const double anchor = std::clamp(alignY, 0.0, 1.0);
    const int top = static_cast<int>(std::lround((source.height() - height) * anchor));
    return {0, top, source.width(), std::max(1, height)};
}

}  // namespace halo::app
