#pragma once

#include "mpv/MpvPlayer.h"

#include <QElapsedTimer>
#include <QFile>
#include <QObject>
#include <QString>
#include <QTimer>

#include <optional>

namespace halo::app {

/// A diagnostic log of how smoothly video plays, for finding stutter in a
/// normal session: started only when `HALO_PLAYBACK_STATS` names a file.
///
/// While a file is open it writes one line a second: the frames mpv dropped,
/// showed late or mistimed in that second, the stream's buffer and read
/// rate, how many seek-bar previews were decoded, and how late this tick
/// itself ran, which shows the GUI thread being held up. A line is written
/// when each file opens and ends too. Source URLs carry add-on keys, so the
/// log never names one, only whether the source is a stream or a file.
/// GUI thread only.
class PlaybackStats : public QObject {
    Q_OBJECT

public:
    /// `player` outlives this object. Check `isOpen()`: a file that cannot be
    /// opened leaves it inert.
    PlaybackStats(mpv::MpvPlayer& player, const QString& path, QObject* parent = nullptr);

    PlaybackStats(const PlaybackStats&) = delete;
    PlaybackStats& operator=(const PlaybackStats&) = delete;

    [[nodiscard]] bool isOpen() const { return file_.isOpen(); }

    /// A seek-bar preview frame was delivered.
    void notePreviewFrame() { ++previewFrames_; }

private:
    /// mpv's frame counters at one moment; missing ones read as 0.
    struct Counters {
        double dropped = 0.0;
        double decoderDropped = 0.0;
        double delayed = 0.0;
        double mistimed = 0.0;
    };

    void begin();
    /// Writes the video's format, once its first frame is up.
    void describe();
    void sample();
    void end();
    [[nodiscard]] Counters counters() const;
    [[nodiscard]] double number(const char* name) const;
    void writeLine(const QString& text);

    mpv::MpvPlayer& player_;
    QFile file_;
    QTimer ticks_;
    /// Time since the last tick, to see how late this one ran.
    QElapsedTimer sinceTick_;
    std::optional<Counters> last_;
    int previewFrames_ = 0;
    bool stream_ = false;
};

}  // namespace halo::app
