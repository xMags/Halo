#include "render/gl/GlVideoRenderer.h"

#include "mpv/MpvHandle.h"
#include "render/RepaintRelay.h"

#include <QLoggingCategory>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QSGTexture>
#include <QtQuick/qsgtexture_platform.h>

#include <mpv/render.h>
#include <mpv/render_gl.h>

#include <array>

namespace halo::video {

namespace {

Q_LOGGING_CATEGORY(lcVideo, "halo.video")

/// How mpv finds OpenGL functions: through the context current on the
/// render thread, which is the window's own.
void* procAddress(void* /*context*/, const char* name) {
    QOpenGLContext* const current = QOpenGLContext::currentContext();
    // mpv's callback type is untyped; the cast only drops the function
    // pointer's signature, which mpv restores from the name.
    return current != nullptr ? reinterpret_cast<void*>(current->getProcAddress(name)) : nullptr;
}

/// mpv's render API expects OpenGL's default state (`render_gl.h`, "OpenGL
/// state"), naming GL_BLEND and GL_SCISSOR_TEST, but Qt Quick hands over its
/// context as it last drew the scene, blending on. Hardware-decoded frames
/// then came out black or garbled (seen with NVDEC on NVIDIA). Sets what the
/// scene graph's renderer changes back to the defaults; Qt restores its own
/// state after `endExternalCommands`.
void setDefaultStateForMpv(QOpenGLFunctions& gl) {
    gl.glDisable(GL_BLEND);
    gl.glDisable(GL_SCISSOR_TEST);
    gl.glDisable(GL_DEPTH_TEST);
    gl.glDisable(GL_STENCIL_TEST);
    gl.glDisable(GL_CULL_FACE);
    gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.glDepthMask(GL_TRUE);
}

}  // namespace

std::unique_ptr<GlVideoRenderer> GlVideoRenderer::create(QQuickWindow& window,
                                                         std::shared_ptr<mpv::MpvHandle> handle,
                                                         std::shared_ptr<RepaintRelay> relay,
                                                         QString& error) {
    if (window.rendererInterface()->graphicsApi() != QSGRendererInterface::OpenGL) {
        error = QStringLiteral("the window does not render with OpenGL");
        return nullptr;
    }
    std::unique_ptr<GlVideoRenderer> self(
        new GlVideoRenderer(window, std::move(handle), std::move(relay)));
    self->context_ = QOpenGLContext::currentContext();
    if (self->context_ == nullptr) {
        error = QStringLiteral("no OpenGL context is current on the render thread");
        return nullptr;
    }

    const mpv::MpvApi& api = self->handle_->api();
    mpv_opengl_init_params init{&procAddress, nullptr};
    // mpv's parameter list is a C array of untyped values.
    std::array params{
        mpv_render_param{MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(MPV_RENDER_API_TYPE_OPENGL)},
        mpv_render_param{MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &init},
        mpv_render_param{MPV_RENDER_PARAM_INVALID, nullptr},
    };
    const int created = api.renderContextCreate(&self->render_, self->handle_->get(), params.data());
    if (created < 0) {
        self->render_ = nullptr;
        error = QStringLiteral("mpv refused the OpenGL context: %1")
                    .arg(QString::fromUtf8(api.errorString(created)));
        return nullptr;
    }
    api.renderContextSetUpdateCallback(
        self->render_,
        [](void* context) { static_cast<RepaintRelay*>(context)->request(); },
        self->relay_.get());
    return self;
}

GlVideoRenderer::GlVideoRenderer(QQuickWindow& window, std::shared_ptr<mpv::MpvHandle> handle,
                                 std::shared_ptr<RepaintRelay> relay)
    : window_(window), handle_(std::move(handle)), relay_(std::move(relay)) {}

GlVideoRenderer::~GlVideoRenderer() {
    if (render_ != nullptr) {
        // After this returns mpv calls neither the update callback nor GL.
        handle_->api().renderContextFree(render_);
    }
    releaseTarget();
}

void GlVideoRenderer::releaseTarget() {
    sceneTexture_.reset();
    // The scene graph deletes nodes with the window's context current; with
    // none current there is nothing left to delete them in.
    if (QOpenGLContext* const current = QOpenGLContext::currentContext();
        current != nullptr && (texture_ != 0 || framebuffer_ != 0)) {
        QOpenGLFunctions* const gl = current->functions();
        gl->glDeleteFramebuffers(1, &framebuffer_);
        gl->glDeleteTextures(1, &texture_);
    }
    texture_ = 0;
    framebuffer_ = 0;
}

QSGTexture* GlVideoRenderer::prepare(QSize pixelSize) {
    if (!error_.isEmpty() || render_ == nullptr) {
        return nullptr;
    }
    const QSize size = pixelSize.expandedTo(QSize(1, 1));
    if (texture_ == 0 || size != size_) {
        if (!createTarget(size)) {
            return nullptr;
        }
    }
    pending_ = true;
    return sceneTexture_.get();
}

bool GlVideoRenderer::createTarget(QSize pixelSize) {
    releaseTarget();
    QOpenGLFunctions* const gl = context_->functions();
    gl->glGenTextures(1, &texture_);
    gl->glBindTexture(GL_TEXTURE_2D, texture_);
    gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, pixelSize.width(), pixelSize.height(), 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, nullptr);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl->glBindTexture(GL_TEXTURE_2D, 0);
    gl->glGenFramebuffers(1, &framebuffer_);
    gl->glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
    gl->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture_, 0);
    const GLenum status = gl->glCheckFramebufferStatus(GL_FRAMEBUFFER);
    gl->glBindFramebuffer(GL_FRAMEBUFFER, context_->defaultFramebufferObject());
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        error_ = QStringLiteral("no %1x%2 video framebuffer (status 0x%3)")
                     .arg(pixelSize.width())
                     .arg(pixelSize.height())
                     .arg(status, 4, 16, QLatin1Char('0'));
        qCWarning(lcVideo).noquote() << error_;
        releaseTarget();
        return false;
    }
    sceneTexture_.reset(QNativeInterface::QSGOpenGLTexture::fromNative(
        texture_, &window_, pixelSize, QQuickWindow::TextureIsOpaque));
    size_ = pixelSize;
    return true;
}

void GlVideoRenderer::render() {
    if (!pending_ || render_ == nullptr || framebuffer_ == 0) {
        return;
    }
    pending_ = false;
    window_.beginExternalCommands();
    setDefaultStateForMpv(*context_->functions());
    mpv_opengl_fbo target{static_cast<int>(framebuffer_), size_.width(), size_.height(), 0};
    // Not flipped: a texture wrapped with QSGOpenGLTexture is sampled with
    // GL's own orientation, the one mpv draws an FBO in (flipping it showed
    // the picture upside down).
    int flip = 0;
    std::array params{
        mpv_render_param{MPV_RENDER_PARAM_OPENGL_FBO, &target},
        mpv_render_param{MPV_RENDER_PARAM_FLIP_Y, &flip},
        mpv_render_param{MPV_RENDER_PARAM_INVALID, nullptr},
    };
    rendered_ = handle_->api().renderContextRender(render_, params.data()) >= 0;
    window_.endExternalCommands();
}

void GlVideoRenderer::frameSwapped() {
    if (render_ != nullptr && rendered_) {
        handle_->api().renderContextReportSwap(render_);
    }
    rendered_ = false;
}

std::unique_ptr<VideoRenderer> createVideoRenderer(QQuickWindow& window,
                                                   std::shared_ptr<mpv::MpvHandle> handle,
                                                   std::shared_ptr<RepaintRelay> relay,
                                                   QString& unsupported) {
    return GlVideoRenderer::create(window, std::move(handle), std::move(relay), unsupported);
}

}  // namespace halo::video
