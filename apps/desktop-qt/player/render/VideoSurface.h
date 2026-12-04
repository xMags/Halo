#pragma once

#include "mpv/MpvPlayer.h"

#include <QPointer>
#include <QQuickItem>
#include <QString>

#include <memory>

namespace halo::video {

class RepaintRelay;

/// The video picture as an item in the Qt Quick scene: whatever is drawn
/// above it in the scene is drawn over the video, in one window.
///
/// The player must use `MpvPlayer::Output::RenderApi`. The item draws mpv's
/// frames through the window's own graphics device (`VideoRenderer`); it
/// shows nothing until a player is set, and keeps showing nothing when the
/// renderer fails (`error` says why).
///
/// GUI thread, like any item; its node and renderer live on the render
/// thread (see `VideoRenderer`).
class VideoSurface : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(halo::mpv::MpvPlayer* player READ player WRITE setPlayer NOTIFY playerChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    explicit VideoSurface(QQuickItem* parent = nullptr);
    ~VideoSurface() override;
    VideoSurface(const VideoSurface&) = delete;
    VideoSurface& operator=(const VideoSurface&) = delete;

    [[nodiscard]] mpv::MpvPlayer* player() const { return player_; }
    /// Set once: mpv binds one render context to one player for good.
    void setPlayer(mpv::MpvPlayer* player);
    [[nodiscard]] QString error() const { return error_; }

signals:
    void playerChanged();
    void errorChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;

private:
    /// From the render thread: records a failure on the GUI thread.
    void reportError(const QString& message);

    QPointer<mpv::MpvPlayer> player_;
    std::shared_ptr<RepaintRelay> relay_;
    QString error_;
    // Render thread only, during sync: set once a renderer failed, so no
    // further node is made.
    bool failed_ = false;
};

}  // namespace halo::video
