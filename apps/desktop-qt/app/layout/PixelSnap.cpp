#include "layout/PixelSnap.h"

#include <algorithm>
#include <cmath>

namespace halo::app {

namespace {

double snapped(double value, double ratio) {
    return std::round(value * ratio) / ratio;
}

}  // namespace

PixelSnap snapBox(QPointF origin, QSizeF size, double ratio, bool keepSize) {
    PixelSnap snap;
    if (!(ratio > 0.0) || !std::isfinite(ratio)) {
        return snap;
    }
    const double left = snapped(origin.x(), ratio);
    const double top = snapped(origin.y(), ratio);
    snap.offset = {left - origin.x(), top - origin.y()};
    if (keepSize) {
        return snap;
    }
    if (size.width() > 0.0) {
        const double right = snapped(origin.x() + size.width(), ratio);
        snap.scale.setWidth((right - left) / size.width());
    }
    if (size.height() > 0.0) {
        const double bottom = snapped(origin.y() + size.height(), ratio);
        snap.scale.setHeight((bottom - top) / size.height());
    }
    return snap;
}

double wholeDevicePixels(double logical, double ratio) {
    if (!(ratio > 0.0) || !std::isfinite(ratio) || !(logical > 0.0)) {
        return logical;
    }
    return std::max(1.0, std::round(logical * ratio)) / ratio;
}

}  // namespace halo::app
