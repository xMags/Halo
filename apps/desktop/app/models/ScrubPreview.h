#pragma once

#include "mpv/MpvApi.h"
#include "mpv/ScrubPreviewSource.h"

#include <QImage>
#include <QObject>
#include <QQuickImageProvider>
#include <QtQml/qqmlregistration.h>

#include <memory>
#include <mutex>

namespace halo::app {

/// The latest preview picture, shared between the model (GUI thread) and the
/// image provider (which the scene graph may call from its loader thread).
class ScrubImageStore {
public:
    void set(QImage image);
    [[nodiscard]] QImage get() const;

private:
    mutable std::mutex mutex_;
    QImage image_;
};

/// Serves `image://scrubpreview/<serial>`: the newest picture, whatever the
/// serial says (the serial only makes the URL change so QML reloads it).
class ScrubImageProvider final : public QQuickImageProvider {
public:
    static constexpr auto kProviderId = "scrubpreview";

    explicit ScrubImageProvider(std::shared_ptr<ScrubImageStore> store);
    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

private:
    std::shared_ptr<ScrubImageStore> store_;
};

/// Hover thumbnails for the seek bar. QML asks for a time; when its frame has
/// decoded, `serial` changes and the picture is at `image://scrubpreview/<serial>`.
/// A request that was superseded or failed never changes `serial`; `pending`
/// and `current` say whether the picture shown answers the latest request.
class ScrubPreview : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    /// 0 until the first frame of this video arrives; then it changes with
    /// every new frame.
    Q_PROPERTY(int serial READ serial NOTIFY frameChanged FINAL)
    /// The time of the shown frame, which can lag the time last asked for.
    Q_PROPERTY(double frameSeconds READ frameSeconds NOTIFY frameChanged FINAL)
    /// The shown frame's size ratio, width over height; 16/9 until known.
    Q_PROPERTY(double aspect READ aspect NOTIFY frameChanged FINAL)
    /// The latest request has not been answered yet.
    Q_PROPERTY(bool pending READ pending NOTIFY stateChanged FINAL)
    /// The picture shown answers the latest request. False while one is on
    /// its way and after one failed: the picture is then of another moment.
    Q_PROPERTY(bool current READ current NOTIFY stateChanged FINAL)

public:
    /// `api` is the loaded libmpv; null makes every request a no-op.
    explicit ScrubPreview(std::shared_ptr<const mpv::MpvApi> api, QObject* parent = nullptr);

    [[nodiscard]] std::shared_ptr<ScrubImageStore> store() const { return store_; }
    [[nodiscard]] int serial() const noexcept { return serial_; }
    [[nodiscard]] double frameSeconds() const noexcept { return frameSeconds_; }
    [[nodiscard]] double aspect() const noexcept { return aspect_; }
    [[nodiscard]] bool pending() const noexcept { return pending_; }
    [[nodiscard]] bool current() const noexcept { return current_; }

    /// The video being previewed. Nothing is decoded until a request.
    void open(const QString& source, const QStringList& headerLines = {});
    void close();

    Q_INVOKABLE void requestAt(double seconds);

signals:
    void frameChanged();
    void stateChanged();

private:
    void onFrame(quint64 id, const mpv::ScrubFrame& frame);
    /// The latest request was answered without a picture.
    void onFailed(quint64 id);
    void setState(bool pending, bool current);

    std::shared_ptr<ScrubImageStore> store_ = std::make_shared<ScrubImageStore>();
    std::unique_ptr<mpv::ScrubPreviewSource> source_;
    quint64 lastRequest_ = 0;
    double requestedSeconds_ = 0.0;
    int serial_ = 0;
    double frameSeconds_ = 0.0;
    double aspect_ = 16.0 / 9.0;
    bool pending_ = false;
    bool current_ = false;
};

}  // namespace halo::app
