#pragma once

#include "mpv/MpvHandle.h"

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>

#include <atomic>
#include <memory>

namespace halo::mpv {

/// Playback state and commands for one mpv instance, for QML.
///
/// mpv draws into a native window of its own (the host window named at
/// construction) through its own GPU output, which is what lets HDR video
/// reach an HDR display. The interface is a second window above it.
///
/// Lives on the GUI thread. libmpv's events arrive on its own threads through
/// a wakeup callback; that callback only posts a queued call here, and the
/// events are read on the GUI thread, so every property below changes there.
class MpvPlayer : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QString errorText READ errorText CONSTANT)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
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

public:
    /// Where the picture goes.
    enum class Output {
        /// mpv paints a native window itself (`hostWindowId`).
        HostWindow,
        /// mpv draws through its render API into a texture the app owns
        /// (`VideoSurface`); no window id.
        RenderApi,
    };

    /// With `Output::HostWindow`, `hostWindowId` is the native handle of the
    /// window mpv paints (an HWND on Windows, an X11 window on Linux) and must
    /// outlive this object; with `Output::RenderApi` it is ignored.
    MpvPlayer(Output output, quintptr hostWindowId, QObject* parent = nullptr);
    ~MpvPlayer() override;

    [[nodiscard]] bool available() const noexcept { return handle_ != nullptr; }
    [[nodiscard]] Output output() const noexcept { return output_; }
    /// The mpv instance, for the video item's render context. Null when
    /// libmpv could not be loaded.
    [[nodiscard]] std::shared_ptr<MpvHandle> handle() const { return handle_; }
    [[nodiscard]] QString errorText() const { return errorText_; }
    [[nodiscard]] double position() const noexcept { return position_; }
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
    void positionChanged();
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
    void fileLoaded();
    void endReached();
    /// `status` is mpv's error code: 0 or more on success, negative on failure.
    void commandFinished(quint64 id, int status);

private:
    static void onWakeup(void* context);
    void drainEvents();
    void applyProperty(const mpv_event_property& property);

    std::shared_ptr<MpvHandle> handle_;
    Output output_;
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
    double speed_ = 1.0;
    QString hwdec_;
};

}  // namespace halo::mpv
