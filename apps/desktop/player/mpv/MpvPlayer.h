#pragma once

#include "mpv/DecoderMemory.h"
#include "mpv/DecoderWatch.h"
#include "mpv/MpvHandle.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>

namespace halo::mpv {

/// Playback state and commands for one mpv instance, for QML.
///
/// Lives on the GUI thread. libmpv's events arrive on its own threads through
/// a wakeup callback; that callback only posts a queued call here, and the
/// events are read on the GUI thread, so every property below changes there.
class MpvPlayer : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QString errorText READ errorText CONSTANT)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    /// Where playback is headed (see `intendedPosition()`).
    Q_PROPERTY(double intendedPosition READ intendedPosition NOTIFY intendedPositionChanged)
    Q_PROPERTY(double duration READ duration NOTIFY durationChanged)
    /// How far ahead the demuxer has read, as a time in the file (0 when unknown).
    Q_PROPERTY(double bufferedTo READ bufferedTo NOTIFY bufferedToChanged)
    Q_PROPERTY(bool paused READ paused WRITE setPaused NOTIFY pausedChanged)
    Q_PROPERTY(bool buffering READ buffering NOTIFY bufferingChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY mutedChanged)
    /// The picture is cropped to fill the window instead of showing its bars (`panscan`).
    Q_PROPERTY(bool fill READ fill WRITE setFill NOTIFY fillChanged)
    /// Why the file could not be played (mpv's words), empty while it plays or loads.
    Q_PROPERTY(QString playbackError READ playbackError NOTIFY playbackErrorChanged)
    Q_PROPERTY(double speed READ speed WRITE setSpeed NOTIFY speedChanged)
    Q_PROPERTY(QString hwdec READ hwdec NOTIFY hwdecChanged)
    /// The video is decoding on the graphics card now.
    Q_PROPERTY(bool hardwareDecoding READ hardwareDecoding NOTIFY hwdecChanged)
    /// The decoded picture as displayed (`video-params/dw`, `dh`), 0 until known.
    Q_PROPERTY(int videoWidth READ videoWidth NOTIFY videoFormatChanged)
    Q_PROPERTY(int videoHeight READ videoHeight NOTIFY videoFormatChanged)
    /// Its transfer (`video-params/gamma`), such as `pq` or `hlg`.
    Q_PROPERTY(QString videoGamma READ videoGamma NOTIFY videoFormatChanged)
    /// Dolby Vision, which this libmpv reports as the picture's colour matrix.
    Q_PROPERTY(bool dolbyVision READ dolbyVision NOTIFY videoFormatChanged)
    /// The file has shown its first frame since it was opened.
    Q_PROPERTY(bool firstFrameReady READ firstFrameReady NOTIFY firstFrameReadyChanged)
    /// A seek was asked for and playback has not picked up after it yet.
    Q_PROPERTY(bool seekPending READ seekPending NOTIFY seekPendingChanged)

public:
    /// mpv draws through its render API (`vo=libmpv`): the picture appears
    /// once a `VideoSurface` is given this player.
    /// Reads the device's decoding preference on each open. With it on, a
    /// file whose hardware decoder fails moves to software decoding mid-file
    /// (see `fellBackToSoftware`). With a `memory`, the failure is kept and
    /// later files in that codec start in software, and a hardware decoder
    /// that takes the process down is found at the next start (see
    /// `DecoderMemory`); without one, the next file tries the hardware again.
    /// `memory` is not owned and outlives the player.
    MpvPlayer(std::function<bool()> hardwareDecoding, DecoderMemory* memory,
              QObject* parent = nullptr);
    explicit MpvPlayer(std::function<bool()> hardwareDecoding, QObject* parent = nullptr);
    ~MpvPlayer() override;

    /// Keep the video surface alive until shutdownFinished. Unlike stop(),
    /// this permanently ends playback and can also cancel an in-flight open.
    void shutdown();

    [[nodiscard]] bool available() const noexcept { return handle_ != nullptr; }
    /// The mpv instance, for the video item's render context. Null when
    /// libmpv could not be loaded.
    [[nodiscard]] std::shared_ptr<MpvHandle> handle() const { return handle_; }
    [[nodiscard]] QString errorText() const { return errorText_; }
    [[nodiscard]] double position() const noexcept { return position_; }
    /// Where playback is headed: the point of a seek that has not landed
    /// yet, else `position`. What to save as the viewer's place, since a
    /// seek can take seconds on a stream.
    [[nodiscard]] double intendedPosition() const noexcept;
    [[nodiscard]] double duration() const noexcept { return duration_; }
    [[nodiscard]] double bufferedTo() const noexcept { return bufferedTo_; }
    [[nodiscard]] bool paused() const noexcept { return paused_; }
    [[nodiscard]] bool buffering() const noexcept { return buffering_; }
    [[nodiscard]] double volume() const noexcept { return volume_; }
    [[nodiscard]] bool muted() const noexcept { return muted_; }
    [[nodiscard]] bool fill() const noexcept { return fill_; }
    [[nodiscard]] QString playbackError() const { return playbackError_; }
    [[nodiscard]] double speed() const noexcept { return speed_; }
    [[nodiscard]] QString hwdec() const { return hwdec_; }
    [[nodiscard]] bool hardwareDecoding() const;
    [[nodiscard]] int videoWidth() const noexcept { return videoWidth_; }
    [[nodiscard]] int videoHeight() const noexcept { return videoHeight_; }
    [[nodiscard]] QString videoGamma() const { return videoGamma_; }
    [[nodiscard]] bool dolbyVision() const noexcept { return dolbyVision_; }
    [[nodiscard]] bool firstFrameReady() const noexcept { return firstFrameReady_; }
    [[nodiscard]] bool seekPending() const noexcept { return seekPending_; }

    /// The audio output's own level for this player's stream (`ao-volume`,
    /// `ao-mute`): the desktop's per-app volume where the output has one
    /// (PipeWire, PulseAudio). Empty while no audio output is open.
    struct OutputLevel {
        /// As the output takes it: a linear gain for PipeWire, the
        /// desktop's slider scale for PulseAudio; 100 is full.
        double percent = 100.0;
        bool muted = false;
        /// mpv's name for the output (`current-ao`), such as `pipewire`.
        QString output;
    };
    [[nodiscard]] std::optional<OutputLevel> outputLevel() const;
    /// Sets the output's level, and with `unmute` lifts its mute. False when
    /// no output is open or it has no level of its own.
    [[nodiscard]] bool setOutputLevel(double percent, bool unmute);

    void setPaused(bool paused);
    void setVolume(double percent);
    void setMuted(bool muted);
    void setFill(bool fill);
    void setSpeed(double factor);

    /// `headerLines` are the `Name: value` request headers this stream needs;
    /// they replace the last stream's, so one host never gets another's.
    Q_INVOKABLE void loadFile(const QString& target, const QStringList& headerLines = {});
    /// Unloads the file, leaving the player idle.
    Q_INVOKABLE void stop();
    Q_INVOKABLE void togglePause();
    Q_INVOKABLE void seekRelative(double seconds);
    Q_INVOKABLE void seekAbsolute(double seconds);
    /// The viewer's way out of a hardware decoder that draws a wrong picture,
    /// which nothing here can see: software decoding takes over where the
    /// video plays, and (with a `DecoderMemory`) later files in its codec
    /// start in software. Does nothing unless `hardwareDecoding`.
    Q_INVOKABLE void useSoftwareDecoding();
    /// Seeks to where the viewer left off. The point may lie past this
    /// file's end (it was saved from another copy, or the length is not known
    /// yet): if the file ends before playback moves on from it, it starts
    /// again from the beginning instead of counting as played out.
    void resumeFrom(double seconds);

    /// Reads any mpv property as text; empty when it has no value. A quick
    /// in-memory read, safe on the GUI thread.
    [[nodiscard]] QString propertyString(const QByteArray& name) const;

    /// Sets any mpv property from text. False when mpv refuses it.
    bool setPropertyString(const QByteArray& name, const QByteArray& value);

    /// Runs an mpv command without waiting for it: some (adding a subtitle
    /// from a URL, saving a screenshot) take as long as their I/O does, and
    /// the GUI thread must not wait. `commandFinished` reports the outcome
    /// with the id returned here. Returns 0 when the command was not sent.
    quint64 commandAsync(const QStringList& arguments);

signals:
    void shutdownFinished();
    void positionChanged();
    void intendedPositionChanged();
    void durationChanged();
    void bufferedToChanged();
    void pausedChanged();
    void bufferingChanged();
    void volumeChanged();
    void mutedChanged();
    void fillChanged();
    void playbackErrorChanged();
    void speedChanged();
    void hwdecChanged();
    void videoFormatChanged();
    void firstFrameReadyChanged();
    void seekPendingChanged();
    /// The file's chapters changed (it opened, or closed): read them from
    /// `chapter-list` with `propertyString`.
    void chaptersChanged();
    void fileLoaded();
    /// The file was closed: played out, replaced, stopped or failed.
    void fileEnded();
    /// The video played out to its end. A stream cut short ends with a
    /// `playbackError` instead.
    void endReached();
    /// Playback moved back from the end `endReached` reported (the viewer
    /// sought back): the video plays on.
    void endLeft();
    /// The hardware decoder failed on this file and software decoding took
    /// over, where it played. Once per file.
    void fellBackToSoftware();
    /// `status` is mpv's error code: 0 or more on success, negative on failure.
    void commandFinished(quint64 id, int status);

private:
    static void onWakeup(void* context);
    void drainEvents();
    void applyProperty(const mpv_event_property& property);
    void setSeekPending(bool pending);
    /// Sends a seek `command` headed for `target` seconds and remembers the
    /// point until the seek lands.
    void seekTo(double target, const QStringList& command);
    void forgetSeek();
    /// Sets the seek point, announcing a change of where playback is headed.
    void setSeekTarget(std::optional<double> target);
    /// Feeds the decoder watch one sample, and falls back when it says so.
    void checkDecoder();
    /// Moves this file to software decoding, keeping its place.
    void fallBackToSoftware();
    /// mpv's `hwdec-current` changed to `next`.
    void noteDecoder(const QString& next);
    /// The playing video's codec as FFmpeg names it (`hevc`); empty when none.
    [[nodiscard]] QString videoCodec() const;
    /// The codecs of the file's video tracks, cover art included.
    [[nodiscard]] QStringList videoTrackCodecs() const;
    /// mpv's `on_preloaded` hook: the file's decoders are about to start.
    /// Marks a hardware decoding attempt in `memory_` when one may start.
    void beginDecoderAttempt();
    /// The file opened: the attempt learns its codec, or ends when its video
    /// cannot decode in hardware.
    void noteLoadedCodec();
    /// Ends the open decoding attempt, if any, as a clean one.
    void endDecoderAttempt();

    std::function<bool()> hardwareDecoding_;
    DecoderMemory* memory_ = nullptr;
    /// mpv's own `hwdec-codecs`, which remembered failures are taken out of.
    QStringList hardwareCodecs_;
    /// What the open file may decode in hardware: `hardwareCodecs_` less the
    /// remembered failures; empty when it decodes in software.
    QStringList allowedCodecs_;
    /// The last `loadFile` allowed a hardware decoder.
    bool hardwareAllowed_ = false;
    /// A file that may decode in hardware is open, and `memory_` holds its
    /// attempt (see `DecoderMemory::beginAttempt`).
    bool attemptOpen_ = false;
    /// How long this file has played on its hardware decoder, in seconds.
    double hardwareSeconds_ = 0.0;
    std::shared_ptr<MpvHandle> handle_;
    bool shuttingDown_ = false;
    QString errorText_;
    std::atomic_bool wakeupQueued_{false};
    quint64 nextCommandId_ = 1;

    double position_ = 0.0;
    double duration_ = 0.0;
    double bufferedTo_ = 0.0;
    bool paused_ = false;
    bool buffering_ = false;
    double volume_ = 100.0;
    bool muted_ = false;
    bool fill_ = false;
    QString playbackError_;
    /// Whether `playbackError_` says the source stopped short (an early end
    /// of file), which playing again clears.
    bool stoppedShort_ = false;
    /// The point of a resume seek until playback has moved on from it.
    std::optional<double> resumeTarget_;
    /// Whether the end was reported and playback is still held there.
    bool atEnd_ = false;
    /// The point of the last seek, until it landed: mpv acknowledged the
    /// command (`seekCommand_`, then `seekQueued_`), playback restarted
    /// after it (`seekLanded_`), and the next position came in.
    std::optional<double> seekTarget_;
    quint64 seekCommand_ = 0;
    bool seekQueued_ = false;
    bool seekLanded_ = false;
    double speed_ = 1.0;
    QString hwdec_;
    int videoWidth_ = 0;
    int videoHeight_ = 0;
    QString videoGamma_;
    bool dolbyVision_ = false;
    bool firstFrameReady_ = false;
    bool seekPending_ = false;
    /// Watches a hardware decoder for failures mpv does not catch, from the
    /// first sample after a file opens with hardware decoding allowed.
    DecoderWatch decoderWatch_;
    QTimer decoderTimer_;
    QElapsedTimer decoderClock_;
    /// This file moved to software decoding (`fellBackToSoftware`).
    bool fellBack_ = false;
};

}  // namespace halo::mpv
