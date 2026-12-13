#pragma once

#include <QPointF>
#include <QSizeF>

namespace halo::app {

/// How to move and stretch a box so its edges land on whole device pixels:
/// draw it shifted by `offset` and scaled by `scale` about its own origin.
struct PixelSnap {
    QPointF offset;
    QSizeF scale{1.0, 1.0};

    bool operator==(const PixelSnap&) const = default;
};

/// The snap for a box whose top-left sits at `origin` in window
/// coordinates, `size` large, on a display of `ratio` device pixels per
/// logical pixel. Each edge goes to the nearest device pixel, so a box keeps
/// its size to within one device pixel and neighbouring boxes that share an
/// edge still share it. With `keepSize` only the origin moves (text: its
/// glyphs must not be stretched). A ratio that is not positive, or an empty
/// side, leaves that part alone.
[[nodiscard]] PixelSnap snapBox(QPointF origin, QSizeF size, double ratio, bool keepSize);

/// Whether two snaps draw the same: their shifts and stretches differ by
/// less than anything a display shows. A box that moved by whole device
/// pixels gets a snap that differs from its last only by floating-point
/// rounding, and taking that for a change would redraw it on every frame of
/// a scroll.
[[nodiscard]] bool sameOnScreen(const PixelSnap& a, const PixelSnap& b);

/// `logical` pixels rounded to whole device pixels, at least one: a border
/// or a divider that covers exact pixels instead of smearing over two. Zero
/// (no border) stays zero.
[[nodiscard]] double wholeDevicePixels(double logical, double ratio);

}  // namespace halo::app
