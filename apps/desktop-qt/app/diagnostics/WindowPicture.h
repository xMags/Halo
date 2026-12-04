#pragma once

#include <QImage>

class QQuickWindow;

namespace halo::diagnostics {

/// A picture of what the window shows, for snapshots and the self-test.
///
/// On an SDR window that is Qt's grab as it is. On an HDR10 window Qt hands
/// back the swapchain's 10-bit pixels (`R10G10B10A2`, PQ, BT.2020) labelled as
/// 8-bit RGBA, which read as noise; they are decoded here into the SDR picture
/// a screenshot of an HDR desktop gives: light relative to the SDR white,
/// clipped at it, in sRGB.
[[nodiscard]] QImage windowPicture(QQuickWindow& window);

/// The decoding step on its own: `grab` holds packed `R10G10B10A2` PQ pixels
/// in 32-bit words, whatever format it claims. GUI-free, for tests.
[[nodiscard]] QImage sdrPictureFromHdr10(const QImage& grab, double sdrWhiteNits);

}  // namespace halo::diagnostics
