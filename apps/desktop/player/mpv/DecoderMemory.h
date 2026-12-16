#pragma once

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

namespace halo::mpv {

/// Which video codecs failed to decode in hardware on this machine, so later
/// files in them start in software instead of failing the same way again.
///
/// A codec is remembered when playback had to leave its hardware decoder
/// (`recordFailure`), or when the app ended twice in a row while a hardware
/// decoder was starting or running (a driver that crashes or hangs the
/// process): `beginAttempt` marks the store before the decoder runs and a
/// clean end clears it, so a mark left at start-up (`recoverInterrupted`) is
/// an attempt the process did not survive. One such end can be anything (the
/// person killed the app); a second in a row without a good run between is
/// taken as the decoder. An attempt whose codec was not known yet counts
/// against every codec (`kAnyCodec`).
///
/// Failures are forgotten after `kForgetAfterDays`, when the app's version
/// changes (it may bring other decoders) and on `forget`, so a fixed driver
/// gets its chance again. Codec names are FFmpeg's, as mpv's `hwdec-codecs`
/// takes them (`hevc`, `av1`).
///
/// Every change is handed to `persist` at once, before the call returns: the
/// attempt mark must be on disk before the decoder can take the process down.
/// GUI thread only.
class DecoderMemory : public QObject {
    Q_OBJECT

public:
    /// Stands for every codec: an attempt that ended before its codec was known.
    static constexpr auto kAnyCodec = "*";
    static constexpr int kForgetAfterDays = 30;
    /// Unsurvived attempts in a row that block a codec.
    static constexpr int kStrikesToBlock = 2;

    /// `stored` is what `persist` last received, or empty; anything in it that
    /// is unusable is dropped. `appVersion` is this build's.
    DecoderMemory(const QString& appVersion, const QByteArray& stored,
                  std::function<void(const QByteArray&)> persist, QObject* parent = nullptr);

    /// The codecs not to decode in hardware at `nowMs` (milliseconds since the
    /// epoch), sorted; `kAnyCodec` when none should be.
    [[nodiscard]] QStringList blockedCodecs(qint64 nowMs) const;

    /// Playback had to leave the hardware decoder for `codec` (empty when not
    /// known). Ends the open attempt.
    void recordFailure(const QString& codec, qint64 nowMs);

    /// A file's decoder is about to start in hardware, on `codec`; empty when
    /// it is not known yet.
    void beginAttempt(const QString& codec);
    /// The open attempt's codec turned out to be `codec`.
    void noteAttemptCodec(const QString& codec);
    /// The open attempt played long enough to trust the decoder: its codec's
    /// unsurvived attempts are cleared, and the attempt ends.
    void attemptSucceeded();
    /// The file closed, or moved to software, without trouble from the
    /// hardware decoder.
    void endAttempt();

    /// At start-up, before anything plays: an attempt left open means the
    /// last run ended during it.
    void recoverInterrupted(qint64 nowMs);

    /// Forgets every failure, for "Try again".
    void forget();

    /// What `persist` receives.
    [[nodiscard]] QByteArray serialized() const;

signals:
    /// The blocked codecs may have changed.
    void changed();

private:
    void save();
    [[nodiscard]] bool expired(qint64 recordedMs, qint64 nowMs) const;

    QString appVersion_;
    std::function<void(const QByteArray&)> persist_;
    /// Codec -> when it was blocked, in milliseconds since the epoch.
    QHash<QString, qint64> failures_;
    /// Codec -> unsurvived attempts in a row.
    QHash<QString, int> strikes_;
    /// The codec of the open attempt: `kAnyCodec` until known; none when no
    /// attempt is open.
    QString attempt_;
};

}  // namespace halo::mpv
