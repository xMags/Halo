#include "render/VideoSurface.h"

#include "mpv/MpvPlayer.h"
#include "render/RepaintRelay.h"
#include "render/VideoRenderer.h"

#include <QLoggingCategory>
#include <QMetaObject>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>

namespace halo::video {

namespace {

Q_LOGGING_CATEGORY(lcSurface, "halo.video")

/// The item's node: a texture node whose texture mpv draws into. Made and
/// deleted by the scene graph on the render thread; it owns the renderer, so
/// mpv's render context goes with it, before the window's device does.
class VideoNode final : public QObject, public QSGSimpleTextureNode {
public:
    VideoNode(QQuickWindow& window, std::unique_ptr<VideoRenderer> renderer)
        : renderer_(std::move(renderer)) {
        setOwnsTexture(false);
        setFiltering(QSGTexture::Linear);
        // Direct: these come on the render thread, which owns this node.
        connect(&window, &QQuickWindow::beforeRendering, this, [this] { renderer_->render(); },
                Qt::DirectConnection);
        connect(&window, &QQuickWindow::frameSwapped, this, [this] { renderer_->frameSwapped(); },
                Qt::DirectConnection);
    }

    [[nodiscard]] VideoRenderer& renderer() const { return *renderer_; }

private:
    std::unique_ptr<VideoRenderer> renderer_;
};

}  // namespace

VideoSurface::VideoSurface(QQuickItem* parent)
    : QQuickItem(parent), relay_(std::make_shared<RepaintRelay>(this)) {
    setFlag(ItemHasContents, true);
}

VideoSurface::~VideoSurface() {
    // mpv may still hold the relay through a node the render thread has not
    // deleted yet; from here on it reaches nothing.
    relay_->detach();
}

void VideoSurface::setPlayer(mpv::MpvPlayer* player) {
    if (player_ == player) {
        return;
    }
    if (player_ != nullptr) {
        qCWarning(lcSurface) << "VideoSurface: the player can be set only once";
        return;
    }
    player_ = player;
    emit playerChanged();
    update();
}

QSGNode* VideoSurface::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* /*data*/) {
    auto* node = static_cast<VideoNode*>(oldNode);
    QQuickWindow* const target = window();
    if (node == nullptr) {
        if (failed_ || player_ == nullptr || target == nullptr ||
            player_->output() != mpv::MpvPlayer::Output::RenderApi || !player_->handle()) {
            return nullptr;
        }
        QString unsupported;
        std::unique_ptr<VideoRenderer> renderer =
            createVideoRenderer(*target, player_->handle(), relay_, unsupported);
        if (!renderer) {
            failed_ = true;
            reportError(unsupported);
            return nullptr;
        }
        node = new VideoNode(*target, std::move(renderer));
    }
    const QSize pixels = (size() * target->effectiveDevicePixelRatio()).toSize();
    QSGTexture* const texture = node->renderer().prepare(pixels);
    if (texture == nullptr) {
        failed_ = true;
        reportError(node->renderer().error());
        delete node;
        return nullptr;
    }
    node->setTexture(texture);
    node->setRect(boundingRect());
    node->markDirty(QSGNode::DirtyMaterial);
    return node;
}

void VideoSurface::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        update();
    }
}

void VideoSurface::reportError(const QString& message) {
    qCWarning(lcSurface).noquote() << "video item:" << message;
    // Queued: this runs during the render thread's sync.
    QMetaObject::invokeMethod(
        this,
        [this, message] {
            error_ = message;
            emit errorChanged();
        },
        Qt::QueuedConnection);
}

}  // namespace halo::video
