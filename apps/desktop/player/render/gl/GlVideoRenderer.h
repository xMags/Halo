#pragma once

#include "render/VideoRenderer.h"

#include <QSize>
#include <QString>

#include <memory>

class QOpenGLContext;
struct mpv_render_context;

namespace halo::video {

/// mpv's OpenGL render API on Qt Quick's own OpenGL context: mpv draws each
/// frame into a texture this object owns (through a framebuffer object),
/// which the scene graph samples without a copy. SDR only. Render thread
/// only (see `VideoRenderer`); every call runs with the window's context
/// current.
class GlVideoRenderer final : public VideoRenderer {
public:
    /// Null, with `error` filled, when the window does not render with
    /// OpenGL or mpv refuses the context.
    [[nodiscard]] static std::unique_ptr<GlVideoRenderer> create(
        QQuickWindow& window, std::shared_ptr<mpv::MpvHandle> handle,
        std::shared_ptr<RepaintRelay> relay, QString& error);

    ~GlVideoRenderer() override;
    GlVideoRenderer(const GlVideoRenderer&) = delete;
    GlVideoRenderer& operator=(const GlVideoRenderer&) = delete;

    QSGTexture* prepare(QSize pixelSize) override;
    void render() override;
    void frameSwapped() override;
    [[nodiscard]] QString error() const override { return error_; }
    [[nodiscard]] VideoOutput output() const override { return {}; }

private:
    GlVideoRenderer(QQuickWindow& window, std::shared_ptr<mpv::MpvHandle> handle,
                    std::shared_ptr<RepaintRelay> relay);
    bool createTarget(QSize pixelSize);
    void releaseTarget();

    QQuickWindow& window_;
    std::shared_ptr<mpv::MpvHandle> handle_;
    // Kept alive while mpv may still call it: until the context is freed.
    std::shared_ptr<RepaintRelay> relay_;
    QOpenGLContext* context_ = nullptr;
    std::unique_ptr<QSGTexture> sceneTexture_;
    mpv_render_context* render_ = nullptr;
    unsigned int texture_ = 0;
    unsigned int framebuffer_ = 0;
    QSize size_;
    QString error_;
    bool pending_ = false;
    bool rendered_ = false;
};

}  // namespace halo::video
