#include "mpv/DecoderWatch.h"

#include <cmath>

namespace halo::mpv {

namespace {

/// Tracks an unbroken run of `active` samples; true once it has lasted
/// `timeout` seconds.
bool lasted(std::optional<double>& since, bool active, double now, double timeout) {
    if (!active) {
        since.reset();
        return false;
    }
    if (!since) {
        since = now;
    }
    return now - *since >= timeout;
}

}  // namespace

void DecoderWatch::reset() {
    waitingSince_.reset();
    frozenSince_.reset();
    laggingSince_.reset();
    frozenAt_ = 0.0;
    decided_ = false;
}

bool DecoderWatch::shouldFallBack(const DecoderSample& sample) {
    if (decided_) {
        return false;
    }
    const bool watching = sample.hardware && sample.bufferedSeconds >= kBufferedSeconds;
    const bool waiting = watching && !sample.firstFrame;
    const bool playing = watching && sample.firstFrame && sample.playing;

    // A position that moved ends the frozen run; the next one counts from here.
    if (frozenSince_ && sample.positionSeconds != frozenAt_) {
        frozenSince_.reset();
    }
    if (!frozenSince_) {
        frozenAt_ = sample.positionSeconds;
    }
    const bool lagging = playing && sample.avsyncSeconds.has_value() &&
                         std::abs(*sample.avsyncSeconds) > kLagSeconds;

    // Every run is updated on every sample, so one that breaks starts over.
    const bool noFirstFrame = lasted(waitingSince_, waiting, sample.seconds, kStartTimeoutSeconds);
    const bool frozen = lasted(frozenSince_, playing, sample.seconds, kFrozenTimeoutSeconds);
    const bool behind = lasted(laggingSince_, lagging, sample.seconds, kLagTimeoutSeconds);
    decided_ = noFirstFrame || frozen || behind;
    return decided_;
}

}  // namespace halo::mpv
