#pragma once

#include "mpv/MpvHandle.h"

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include <atomic>
#include <memory>

namespace halo::mpv {

/// Playback state and commands for one mpv instance, for QML.
///
/// Lives on the GUI thread. libmpv's events arrive on its own threads through
/// a wakeup callback; that callback only posts a queued call here, and the
/// events are read on the GUI thread, so every property below changes there.
class MpvPlayer : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Owned by MpvVideo")

    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QString errorText READ errorText CONSTANT)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(double duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY pausedChanged)
    Q_PROPERTY(bool buffering READ buffering NOTIFY bufferingChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(QString hwdec READ hwdec NOTIFY hwdecChanged)

public:
    explicit MpvPlayer(QObject* parent = nullptr);
    ~MpvPlayer() override;

    [[nodiscard]] bool available() const noexcept { return handle_ != nullptr; }
    [[nodiscard]] QString errorText() const { return errorText_; }
    [[nodiscard]] double position() const noexcept { return position_; }
    [[nodiscard]] double duration() const noexcept { return duration_; }
    [[nodiscard]] bool paused() const noexcept { return paused_; }
    [[nodiscard]] bool buffering() const noexcept { return buffering_; }
    [[nodiscard]] double volume() const noexcept { return volume_; }
    [[nodiscard]] QString hwdec() const { return hwdec_; }

    /// Shared with the renderer; null when libmpv is unavailable.
    [[nodiscard]] std::shared_ptr<MpvHandle> handle() const { return handle_; }

    void setVolume(double percent);

    /// Starts playback of a file or URL. If the video renderer has not
    /// attached yet, the load waits for it: libmpv must have its render
    /// context before a file's video starts, or the video output fails.
    Q_INVOKABLE void loadFile(const QString& target);

    /// Called (queued) by the renderer once libmpv's render context exists.
    void onRenderContextReady();
    Q_INVOKABLE void togglePause();
    Q_INVOKABLE void seekRelative(double seconds);
    Q_INVOKABLE void seekAbsolute(double seconds);

signals:
    void positionChanged();
    void durationChanged();
    void pausedChanged();
    void bufferingChanged();
    void volumeChanged();
    void hwdecChanged();
    void fileLoaded();
    void endReached();

private:
    static void onWakeup(void* context);
    void drainEvents();
    void applyProperty(const mpv_event_property& property);
    void runCommand(std::initializer_list<const char*> arguments);

    std::shared_ptr<MpvHandle> handle_;
    QString errorText_;
    std::atomic_bool wakeupQueued_{false};
    bool renderReady_ = false;
    QString pendingTarget_;

    double position_ = 0.0;
    double duration_ = 0.0;
    bool paused_ = false;
    bool buffering_ = false;
    double volume_ = 100.0;
    QString hwdec_;
};

}  // namespace halo::mpv
