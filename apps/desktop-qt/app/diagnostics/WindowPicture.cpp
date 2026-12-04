#include "diagnostics/WindowPicture.h"

#include <QQuickItem>
#include <QQuickWindow>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace halo::diagnostics {

namespace {

constexpr double kM1 = 0.1593017578125;
constexpr double kM2 = 78.84375;
constexpr double kC1 = 0.8359375;
constexpr double kC2 = 18.8515625;
constexpr double kC3 = 18.6875;
constexpr double kPqPeakNits = 10000.0;
constexpr std::uint32_t kTenBits = 1023;

/// A PQ signal (0..1) as light in nits.
double pqToNits(double signal) {
    const double p = std::pow(std::clamp(signal, 0.0, 1.0), 1.0 / kM2);
    return kPqPeakNits * std::pow(std::max(p - kC1, 0.0) / (kC2 - kC3 * p), 1.0 / kM1);
}

std::uint8_t linearToSrgb8(double linear) {
    const double c = std::clamp(linear, 0.0, 1.0);
    const double encoded = c <= 0.0031308 ? 12.92 * c : 1.055 * std::pow(c, 1.0 / 2.4) - 0.055;
    return static_cast<std::uint8_t>(std::lround(encoded * 255.0));
}

/// The 1024 PQ codes as nits, once.
const std::array<double, kTenBits + 1>& nitsOfCode() {
    static const std::array<double, kTenBits + 1> table = [] {
        std::array<double, kTenBits + 1> t{};
        for (std::uint32_t code = 0; code <= kTenBits; ++code) {
            t[code] = pqToNits(static_cast<double>(code) / kTenBits);
        }
        return t;
    }();
    return table;
}

}  // namespace

QImage sdrPictureFromHdr10(const QImage& grab, double sdrWhiteNits) {
    if (grab.isNull() || grab.depth() != 32 || sdrWhiteNits <= 0.0) {
        return {};
    }
    const auto& nits = nitsOfCode();
    QImage picture(grab.size(), QImage::Format_RGB32);
    for (int y = 0; y < grab.height(); ++y) {
        const uchar* const source = grab.constScanLine(y);
        auto* const target = reinterpret_cast<QRgb*>(picture.scanLine(y));
        for (int x = 0; x < grab.width(); ++x) {
            std::uint32_t word = 0;
            // The bytes are the swapchain's, little-endian, whatever the
            // image's declared format says.
            std::memcpy(&word, source + static_cast<std::size_t>(x) * 4, sizeof(word));
            const double r = nits[word & kTenBits] / sdrWhiteNits;
            const double g = nits[(word >> 10) & kTenBits] / sdrWhiteNits;
            const double b = nits[(word >> 20) & kTenBits] / sdrWhiteNits;
            // BT.2020 to BT.709.
            const double r709 = 1.6605 * r - 0.5876 * g - 0.0728 * b;
            const double g709 = -0.1246 * r + 1.1329 * g - 0.0083 * b;
            const double b709 = -0.0182 * r - 0.1006 * g + 1.1187 * b;
            target[x] = qRgb(linearToSrgb8(r709), linearToSrgb8(g709), linearToSrgb8(b709));
        }
    }
    return picture;
}

QImage windowPicture(QQuickWindow& window) {
    const QImage grab = window.grabWindow();
    const QQuickItem* const video = window.findChild<QQuickItem*>(QStringLiteral("videoSurface"));
    if (video == nullptr || !video->property("hdr").toBool()) {
        return grab;
    }
    return sdrPictureFromHdr10(grab, video->property("sdrWhiteNits").toDouble());
}

}  // namespace halo::diagnostics
