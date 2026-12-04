#pragma once

#include <QImage>
#include <QSize>

namespace halo::app {

/// Shrinks `source` to `target` by area averaging: every output pixel is the
/// mean of the source area it covers, partial pixels at its edges weighted by
/// how much of them it covers. The filter Windows' own image scaling uses
/// (Fant), and the sharpest a downscale can be without ringing; Qt's smooth
/// scaling is softer. Done in premultiplied colour, so transparent edges keep
/// no fringe.
///
/// A dimension that grows is scaled by Qt's smooth scaling instead, as
/// averaging only shrinks. Returns a null image for a null source or an empty
/// target. The result is `Format_ARGB32_Premultiplied`. Thread-safe: it
/// touches nothing but its arguments.
[[nodiscard]] QImage areaScale(const QImage& source, QSize target);

/// The part of a `source`-sized picture that covers a `target` frame when
/// scaled to fill it (`PreserveAspectCrop`), cutting the longer side: centred
/// across, and down by `alignY` (0 keeps the top, 0.5 centres, 1 keeps the
/// bottom; clamped to that range).
[[nodiscard]] QRect coverCrop(QSize source, QSize target, double alignY = 0.5);

}  // namespace halo::app
