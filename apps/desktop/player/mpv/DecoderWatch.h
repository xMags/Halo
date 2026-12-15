#pragma once

#include <optional>

namespace halo::mpv {

/// What the player reports about decoding at one moment (see `DecoderWatch`).
struct DecoderSample {
    /// A steady clock, in seconds.
    double seconds = 0.0;
    /// A hardware decoder is decoding this file (`hwdec-current`).
    bool hardware = false;
    /// The file has shown its first frame since it was opened.
    bool firstFrame = false;
    /// Playing: not paused, not waiting for the network, not seeking.
    bool playing = false;
    /// Where playback is (`time-pos`).
    double positionSeconds = 0.0;
    /// How much of the file the demuxer holds ahead (`demuxer-cache-duration`).
    double bufferedSeconds = 0.0;
    /// How far video lags or leads audio (`avsync`); none without both.
    std::optional<double> avsyncSeconds;
};

/// Decides when a hardware decoder has failed in a way mpv does not catch by
/// itself, so playback can move to software decoding. mpv already falls back
/// when a hardware decoder cannot start or its frames fail to decode; this
/// covers one that is up but delivers nothing, stops, or falls behind. Each
/// case counts only while the demuxer holds `kBufferedSeconds` ahead, so a
/// slow network is never taken for a failing decoder:
///
/// - No first frame for `kStartTimeoutSeconds`.
/// - While playing, the position does not move for `kFrozenTimeoutSeconds`.
/// - While playing, video more than `kLagSeconds` off audio for
///   `kLagTimeoutSeconds` in a row.
///
/// A picture that decodes but shows wrong (black, garbled) is invisible here.
/// One file at a time: `reset` when another opens. Not thread-safe: one
/// owner feeds it samples in order.
class DecoderWatch {
public:
    static constexpr double kBufferedSeconds = 3.0;
    static constexpr double kStartTimeoutSeconds = 8.0;
    static constexpr double kFrozenTimeoutSeconds = 4.0;
    static constexpr double kLagSeconds = 1.5;
    static constexpr double kLagTimeoutSeconds = 4.0;

    void reset();

    /// True once, at the sample where the hardware decoder is judged to have
    /// failed; false before, and after until `reset`.
    [[nodiscard]] bool shouldFallBack(const DecoderSample& sample);

private:
    /// When each condition was first seen in an unbroken run of samples.
    std::optional<double> waitingSince_;
    std::optional<double> frozenSince_;
    std::optional<double> laggingSince_;
    /// The position the current frozen run started at.
    double frozenAt_ = 0.0;
    bool decided_ = false;
};

}  // namespace halo::mpv
