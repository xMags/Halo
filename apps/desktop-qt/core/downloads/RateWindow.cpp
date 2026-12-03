#include "downloads/RateWindow.h"

namespace halo::core::downloads {

RateWindow::RateWindow(qint64 windowMs, qint64 nowMs, quint64 bytes) : windowMs_(windowMs) {
    reset(nowMs, bytes);
}

void RateWindow::reset(qint64 nowMs, quint64 bytes) {
    samples_.clear();
    samples_.emplace_back(nowMs, bytes);
}

quint64 RateWindow::record(qint64 nowMs, quint64 bytes) {
    if (samples_.empty()) {
        samples_.emplace_back(nowMs, bytes);
        return 0;
    }
    const auto [lastTime, lastBytes] = samples_.back();
    if (bytes < lastBytes || nowMs < lastTime) {
        // The byte count went backwards or the clock did. Either way the
        // history no longer describes this transfer.
        reset(nowMs, bytes);
        return 0;
    }
    samples_.emplace_back(nowMs, bytes);
    // Drop the oldest samples while the next one still spans the full window,
    // so the average covers the window and not much more.
    while (samples_.size() > 1 && nowMs - samples_[1].first >= windowMs_) {
        samples_.pop_front();
    }
    const auto [oldestTime, oldestBytes] = samples_.front();
    const double seconds = static_cast<double>(nowMs - oldestTime) / 1000.0;
    if (seconds <= 0.0) {
        return 0;
    }
    return static_cast<quint64>(static_cast<double>(bytes - oldestBytes) / seconds);
}

}  // namespace halo::core::downloads
