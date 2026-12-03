#include "mpv/MpvVideoItem.h"

#include <QMetaObject>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QQuickOpenGLUtils>
#include <QQuickWindow>

#include <array>
#include <memory>

namespace halo::mpv {

namespace {

/// What libmpv's callbacks need, kept apart from the renderer so libmpv's
/// threads never touch a half-destroyed renderer. Both objects are QPointers
/// because the GUI thread can delete them while mpv is still calling.
struct CallbackTarget {
    QPointer<QQuickItem> item;
    QPointer<MpvPlayer> player;
};

void* resolveOpenGl(void* context, const char* name) {
    auto* const glContext = static_cast<QOpenGLContext*>(context);
    return reinterpret_cast<void*>(glContext->getProcAddress(name));
}

void requestRepaint(void* context) {
    const auto* const target = static_cast<const CallbackTarget*>(context);
    // Any thread; queued so the item repaints on the GUI thread.
    if (QQuickItem* const item = target->item.data()) {
        QMetaObject::invokeMethod(item, &QQuickItem::update, Qt::QueuedConnection);
    }
}

/// Lives on the render thread with the scene graph's OpenGL context current
/// whenever its members run (Qt's contract for `Renderer`).
class MpvRenderer final : public QQuickFramebufferObject::Renderer {
public:
    MpvRenderer(std::shared_ptr<MpvHandle> handle, QQuickItem* item, MpvPlayer* player)
        : handle_(std::move(handle)), target_(std::make_unique<CallbackTarget>()) {
        target_->item = item;
        target_->player = player;
    }

    ~MpvRenderer() override {
        if (context_ == nullptr) {
            return;
        }
        const MpvApi& lib = handle_->api();
        // Stop callbacks first, then free: libmpv forbids freeing a context
        // that can still call back.
        lib.renderContextSetUpdateCallback(context_, nullptr, nullptr);
        lib.renderContextFree(context_);
    }

    void render() override {
        QOpenGLFramebufferObject* const fbo = framebufferObject();
        if (!handle_ || fbo == nullptr) {
            return;
        }
        if (context_ == nullptr && !createRenderContext()) {
            return;
        }

        const MpvApi& lib = handle_->api();
        // Must be called after each update notification, before rendering.
        static_cast<void>(lib.renderContextUpdate(context_));

        mpv_opengl_fbo target{static_cast<int>(fbo->handle()), fbo->width(), fbo->height(), 0};
        int flipY = 0;  // Qt's framebuffer item is already oriented for the scene
        std::array<mpv_render_param, 3> params{{
            {MPV_RENDER_PARAM_OPENGL_FBO, &target},
            {MPV_RENDER_PARAM_FLIP_Y, &flipY},
            {MPV_RENDER_PARAM_INVALID, nullptr},
        }};
        static_cast<void>(lib.renderContextRender(context_, params.data()));

        // mpv leaves GL state of its own behind; Qt Quick must not inherit it.
        QQuickOpenGLUtils::resetOpenGLState();
    }

    QOpenGLFramebufferObject* createFramebufferObject(const QSize& size) override {
        return new QOpenGLFramebufferObject(size, QOpenGLFramebufferObject::NoAttachment);
    }

private:
    bool createRenderContext() {
        QOpenGLContext* const glContext = QOpenGLContext::currentContext();
        if (glContext == nullptr) {
            return false;
        }

        mpv_opengl_init_params glInit{&resolveOpenGl, glContext};
        std::array<mpv_render_param, 3> params{{
            {MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(MPV_RENDER_API_TYPE_OPENGL)},
            {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &glInit},
            {MPV_RENDER_PARAM_INVALID, nullptr},
        }};

        const MpvApi& lib = handle_->api();
        const int status = lib.renderContextCreate(&context_, handle_->get(), params.data());
        if (status < 0) {
            qWarning("mpv render context creation failed: %s", lib.errorString(status));
            context_ = nullptr;
            return false;
        }
        lib.renderContextSetUpdateCallback(context_, &requestRepaint, target_.get());

        // Only now may the player start a file; see MpvPlayer::loadFile.
        if (MpvPlayer* const player = target_->player.data()) {
            QMetaObject::invokeMethod(player, &MpvPlayer::onRenderContextReady,
                                      Qt::QueuedConnection);
        }
        return true;
    }

    std::shared_ptr<MpvHandle> handle_;
    std::unique_ptr<CallbackTarget> target_;
    mpv_render_context* context_ = nullptr;
};

}  // namespace

MpvVideoItem::MpvVideoItem(QQuickItem* parent)
    : QQuickFramebufferObject(parent), player_(new MpvPlayer(this)) {}

QQuickFramebufferObject::Renderer* MpvVideoItem::createRenderer() const {
    return new MpvRenderer(player_->handle(), const_cast<MpvVideoItem*>(this), player_);
}

}  // namespace halo::mpv
