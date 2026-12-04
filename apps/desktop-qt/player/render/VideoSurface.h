#pragma once

#include "mpv/MpvPlayer.h"
#include "render/VideoRenderer.h"

#include <QPointer>
#include <QQuickItem>
#include <QString>

#include <memory>
#include <optional>

namespace halo::video {

class RepaintRelay;
class VideoTextureProvider;

/// The video picture as an item in the Qt Quick scene: whatever is drawn
/// above it in the scene is drawn over the video, in one window.
///
/// The item draws mpv's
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
    /// The window shows HDR10: the video is PQ in BT.2020, and the rest of
    /// the scene has to be encoded the same way before it reaches the screen
    /// (the window's HDR compositor does that). False until the first frame
    /// says otherwise.
    Q_PROPERTY(bool hdr READ hdr NOTIFY outputChanged)
    /// Windows' SDR white level for the window's display, in nits.
    Q_PROPERTY(double sdrWhiteNits READ sdrWhiteNits NOTIFY outputChanged)
    /// Whether the first frame has said what the output is.
    Q_PROPERTY(bool outputKnown READ outputKnown NOTIFY outputChanged)

public:
    explicit VideoSurface(QQuickItem* parent = nullptr);
    ~VideoSurface() override;
    VideoSurface(const VideoSurface&) = delete;
    VideoSurface& operator=(const VideoSurface&) = delete;

    [[nodiscard]] mpv::MpvPlayer* player() const { return player_; }
    /// Set once: mpv binds one render context to one player for good.
    void setPlayer(mpv::MpvPlayer* player);
    [[nodiscard]] QString error() const { return error_; }
    [[nodiscard]] bool hdr() const { return hdr_; }
    [[nodiscard]] double sdrWhiteNits() const { return sdrWhiteNits_; }
    [[nodiscard]] bool outputKnown() const { return outputKnown_; }

    /// The video texture, for a shader that composites the scene itself.
    [[nodiscard]] bool isTextureProvider() const override { return true; }
    /// Render thread, during sync.
    [[nodiscard]] QSGTextureProvider* textureProvider() const override;

signals:
    void playerChanged();
    void errorChanged();
    void outputChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;
    void releaseResources() override;
    void itemChange(ItemChange change, const ItemChangeData& value) override;

private:
    /// From the render thread: records a failure on the GUI thread.
    void reportError(const QString& message);
    /// From the render thread: publishes what the output is.
    void reportOutput(const VideoOutput& output);
    /// Tells mpv the refresh rate of the display the window is on: through
    /// the render API mpv cannot measure it, and its frame timing needs it.
    void followScreen();

    QMetaObject::Connection screenConnection_;
    QMetaObject::Connection rateConnection_;

    QPointer<mpv::MpvPlayer> player_;
    std::shared_ptr<RepaintRelay> relay_;
    QString error_;
    bool hdr_ = false;
    double sdrWhiteNits_ = 80.0;
    bool outputKnown_ = false;
    // Render thread: made by `textureProvider`, deleted there too.
    mutable VideoTextureProvider* provider_ = nullptr;
    // Render thread: the output last published, so a change is sent once.
    std::optional<VideoOutput> reported_;
    // Render thread only, during sync: set once a renderer failed, so no
    // further node is made.
    bool failed_ = false;
};

}  // namespace halo::video
