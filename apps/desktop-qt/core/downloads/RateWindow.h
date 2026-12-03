#pragma once

#include <QtTypes>

#include <deque>
#include <utility>

namespace halo::core::downloads {

/// Averages one transfer's throughput over a sliding time window. A single
/// progress slice exaggerates TCP bursts and disk stalls; the window reports
/// what the transfer actually sustained. Times are milliseconds on any
/// monotonic clock the caller keeps. The same rules as `rate.rs`.
class RateWindow {
public:
    /// Starts measuring from `bytes` already on disk at `nowMs`.
    RateWindow(qint64 windowMs, qint64 nowMs, quint64 bytes);

    /// Forgets all history and starts again from this byte count.
    void reset(qint64 nowMs, quint64 bytes);

    /// Records the running byte count of the transfer and returns the average
    /// bytes per second over the retained window; 0 until a second sample
    /// exists, and after the count or the clock went backwards.
    quint64 record(qint64 nowMs, quint64 bytes);

private:
    qint64 windowMs_;
    std::deque<std::pair<qint64, quint64>> samples_;
};

}  // namespace halo::core::downloads
