#pragma once

#include <QtGlobal>

#include <deque>
#include <optional>

namespace halo::core {

/// What one playback session showed about the line.
struct LineSession {
    /// The best averaged reading in megabits per second; 0 when none was taken.
    double peakMbps = 0.0;
    /// Playback stopped to buffer after it had started, and not because of a seek.
    bool stalled = false;
};

/// Measures the line while a network stream plays, from what mpv reports:
/// the same sampler as the mobile player's `PlaybackLineSampler`, so both
/// measure a line alike. The player feeds it mpv's `cache-speed` (bytes per
/// second), whether the cache is idle (`demuxer-cache-idle`), stalls
/// (`paused-for-cache`), seeks and the start of playback, and calls `tick`
/// once a second. No timers, threads or I/O here; the caller serializes
/// every call.
///
/// Only seconds in which the cache was actually filling count: once the cache
/// holds what it wants, the download pauses and the speed says nothing about
/// the line. The reading is the best average over a few consecutive filling
/// seconds, so a single burst is not taken for the line's speed.
class LineSampler {
public:
    /// One-second samples averaged into one reading.
    static constexpr int kSampleWindow = 5;
    /// A stall this soon after a seek is the seek's own refill, not a slow line.
    static constexpr qint64 kSeekStallGraceMs = 3'000;

    /// mpv's `cache-speed`; anything but a positive finite number counts as 0.
    void cacheSpeed(std::optional<double> bytesPerSecond);
    /// mpv's `demuxer-cache-idle`; an idle cache breaks the run of samples.
    void cacheIdleChanged(bool idle);
    /// The first frame has played.
    void playbackStarted();
    void seeked(qint64 nowMs);
    /// mpv's `paused-for-cache`.
    void pausedForCache(bool paused, qint64 nowMs);
    /// One second has passed: takes a sample when the cache is filling.
    void tick();

    [[nodiscard]] LineSession session() const { return {peakMbps_, stalled_}; }

private:
    double speedBytesPerSecond_ = 0.0;
    /// Until mpv says otherwise there is no filling cache to measure.
    bool cacheIdle_ = true;
    bool started_ = false;
    std::optional<qint64> lastSeekAtMs_;
    std::deque<double> window_;
    double peakMbps_ = 0.0;
    bool stalled_ = false;
};

}  // namespace halo::core
