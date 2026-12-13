#pragma once

#include "mpv/MpvPlayer.h"
#include "rules/LineSampler.h"
#include "sync/LocalPrefs.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include <optional>

namespace halo::app {

/// Measures this PC's line while a stream plays and keeps the reading in the
/// local preferences, where the sources sheet reads it to tell what plays
/// without buffering. One session runs from a file's load to its end: each
/// second it samples mpv's cache (`core::LineSampler`), and when the file
/// ends the session is folded into the kept reading by `core::foldLineSpeed`.
/// A local file never fills a network cache, so it measures nothing.
/// GUI thread only.
class LineSpeedMeter : public QObject {
    Q_OBJECT

public:
    /// `player` and `prefs` outlive this object.
    LineSpeedMeter(mpv::MpvPlayer& player, core::LocalPrefs& prefs, QObject* parent = nullptr);
    /// Keeps what the session still running has measured.
    ~LineSpeedMeter() override;

    LineSpeedMeter(const LineSpeedMeter&) = delete;
    LineSpeedMeter& operator=(const LineSpeedMeter&) = delete;

private:
    void begin();
    void sample();
    /// Ends the running session, if any, and keeps its reading.
    void finish();

    mpv::MpvPlayer& player_;
    core::LocalPrefs& prefs_;
    /// The running session; empty between files.
    std::optional<core::LineSampler> sampler_;
    QTimer ticks_;
    QElapsedTimer clock_;
};

}  // namespace halo::app
