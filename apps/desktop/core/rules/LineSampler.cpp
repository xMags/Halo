#include "rules/LineSampler.h"

#include <cmath>
#include <cstddef>
#include <numeric>

namespace halo::core {

void LineSampler::cacheSpeed(std::optional<double> bytesPerSecond) {
    const bool usable =
        bytesPerSecond.has_value() && std::isfinite(*bytesPerSecond) && *bytesPerSecond > 0.0;
    speedBytesPerSecond_ = usable ? *bytesPerSecond : 0.0;
}

void LineSampler::cacheIdleChanged(bool idle) {
    cacheIdle_ = idle;
    if (idle) {
        window_.clear();
    }
}

void LineSampler::playbackStarted() {
    started_ = true;
}

void LineSampler::seeked(qint64 nowMs) {
    lastSeekAtMs_ = nowMs;
}

void LineSampler::pausedForCache(bool paused, qint64 nowMs) {
    if (!paused || !started_) {
        return;
    }
    if (lastSeekAtMs_.has_value() && nowMs - *lastSeekAtMs_ < kSeekStallGraceMs) {
        return;
    }
    stalled_ = true;
}

void LineSampler::tick() {
    if (cacheIdle_) {
        window_.clear();
        return;
    }
    window_.push_back(speedBytesPerSecond_ * 8.0 / 1'000'000.0);
    constexpr auto kWindow = static_cast<std::size_t>(kSampleWindow);
    if (window_.size() > kWindow) {
        window_.pop_front();
    }
    if (window_.size() < kWindow) {
        return;
    }
    const double average = std::accumulate(window_.begin(), window_.end(), 0.0) / kSampleWindow;
    if (average > peakMbps_) {
        peakMbps_ = average;
    }
}

}  // namespace halo::core
