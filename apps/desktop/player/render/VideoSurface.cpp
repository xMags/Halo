#include "render/VideoSurface.h"

#include "mpv/MpvPlayer.h"
#include "render/RepaintRelay.h"
#include "render/VideoRenderer.h"

#include <QLoggingCategory>
#include <QMetaObject>
#include <QQuickWindow>
#include <QRunnable>
#include <QScreen>
#include <QSGSimpleTextureNode>
#include <QSGTextureProvider>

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

/// Deletes a texture provider on the render thread, where it lives.
class ProviderCleanup final : public QRunnable {
public:
    explicit ProviderCleanup(QSGTextureProvider* provider) : provider_(provider) {}
    void run() override { delete provider_; }

private:
    QSGTextureProvider* provider_;
};

}  // namespace

/// Hands the current video texture to a shader. Render thread only; the
/// texture belongs to the renderer and is cleared here before it goes.
class VideoTextureProvider final : public QSGTextureProvider {
public:
    [[nodiscard]] QSGTexture* texture() const override { return texture_; }

    void setTexture(QSGTexture* texture) {
        if (texture == texture_) {
            return;
        }
        texture_ = texture;
        emit textureChanged();
    }

private:
    QSGTexture* texture_ = nullptr;
};

VideoSurface::VideoSurface(QQuickItem* parent)
    : QQuickItem(parent), relay_(std::make_shared<RepaintRelay>(this)) {
    setFlag(ItemHasContents, true);
}

VideoSurface::~VideoSurface() {
    // mpv may still hold the relay through a node the render thread has not
    // deleted yet; from here on it reaches nothing.
    relay_->detach();
    // Normally gone through releaseResources(); this covers an item that
    // was never in a window's scene graph long enough for that.
    delete provider_;
}

QSGTextureProvider* VideoSurface::textureProvider() const {
    if (provider_ == nullptr) {
        provider_ = new VideoTextureProvider;
    }
    return provider_;
}

void VideoSurface::itemChange(ItemChange change, const ItemChangeData& value) {
    QQuickItem::itemChange(change, value);
    if (change != ItemSceneChange) {
        return;
    }
    disconnect(screenConnection_);
    if (value.window != nullptr) {
        screenConnection_ =
            connect(value.window, &QWindow::screenChanged, this, &VideoSurface::followScreen);
    }
    followScreen();
}

void VideoSurface::followScreen() {
    disconnect(rateConnection_);
    QQuickWindow* const target = window();
    QScreen* const screen = target != nullptr ? target->screen() : nullptr;
    if (screen == nullptr || player_ == nullptr) {
        return;
    }
    rateConnection_ =
        connect(screen, &QScreen::refreshRateChanged, this, &VideoSurface::followScreen);
    const double rate = screen->refreshRate();
    if (rate > 1.0) {
        static_cast<void>(player_->setPropertyString("override-display-fps",
                                                     QByteArray::number(rate, 'f', 3)));
    }
}

void VideoSurface::releaseResources() {
    if (provider_ == nullptr) {
        return;
    }
    if (QQuickWindow* const target = window()) {
        target->scheduleRenderJob(new ProviderCleanup(provider_),
                                  QQuickWindow::AfterSynchronizingStage);
    } else {
        delete provider_;
    }
    provider_ = nullptr;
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
    followScreen();
    update();
}

QSGNode* VideoSurface::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* /*data*/) {
    auto* node = static_cast<VideoNode*>(oldNode);
    QQuickWindow* const target = window();
    if (node == nullptr) {
        if (failed_ || player_ == nullptr || target == nullptr || !player_->handle()) {
            return nullptr;
        }
        QString unsupported;
        std::unique_ptr<VideoRenderer> renderer =
            createVideoRenderer(*target, player_->handle(), relay_, unsupported);
        if (!renderer) {
            failed_ = true;
            // The last texture went with the old node (after a lost device,
            // say): nothing that reads this item as a texture is handed it.
            if (provider_ != nullptr) {
                provider_->setTexture(nullptr);
            }
            reportError(unsupported);
            return nullptr;
        }
        node = new VideoNode(*target, std::move(renderer));
    }
    const QSize pixels = (size() * target->effectiveDevicePixelRatio()).toSize();
    QSGTexture* const texture = node->renderer().prepare(pixels);
    if (texture == nullptr) {
        failed_ = true;
        if (provider_ != nullptr) {
            provider_->setTexture(nullptr);
        }
        reportError(node->renderer().error());
        delete node;
        return nullptr;
    }
    node->setTexture(texture);
    static_cast<VideoTextureProvider*>(textureProvider())->setTexture(texture);
    if (const VideoOutput output = node->renderer().output(); !reported_ || *reported_ != output) {
        reported_ = output;
        reportOutput(output);
    }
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

void VideoSurface::reportOutput(const VideoOutput& output) {
    // Queued: this runs during the render thread's sync.
    QMetaObject::invokeMethod(
        this,
        [this, output] {
            if (outputKnown_ && output.hdr == hdr_ && output.sdrWhiteNits == sdrWhiteNits_) {
                return;
            }
            outputKnown_ = true;
            hdr_ = output.hdr;
            sdrWhiteNits_ = output.sdrWhiteNits;
            emit outputChanged();
        },
        Qt::QueuedConnection);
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
