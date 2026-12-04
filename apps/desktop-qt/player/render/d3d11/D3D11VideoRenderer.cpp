#include "render/d3d11/D3D11VideoRenderer.h"

#include "mpv/MpvHandle.h"
#include "render/RepaintRelay.h"

#include <QLoggingCategory>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QSGTexture>
#include <rhi/qrhi.h>

#include <mpv/render.h>
#include <mpv/render_d3d11.h>

#include <array>

namespace halo::video {

namespace {

Q_LOGGING_CATEGORY(lcVideo, "halo.video")

QString hresultText(HRESULT result) {
    return QStringLiteral("0x%1").arg(static_cast<quint32>(result), 8, 16, QLatin1Char('0'));
}

}  // namespace

std::unique_ptr<D3D11VideoRenderer> D3D11VideoRenderer::create(
    QQuickWindow& window, std::shared_ptr<mpv::MpvHandle> handle,
    std::shared_ptr<RepaintRelay> relay, QString& error) {
    QSGRendererInterface* const renderer = window.rendererInterface();
    if (renderer->graphicsApi() != QSGRendererInterface::Direct3D11) {
        error = QStringLiteral("the window does not render with Direct3D 11");
        return nullptr;
    }
    std::unique_ptr<D3D11VideoRenderer> self(
        new D3D11VideoRenderer(window, std::move(handle), std::move(relay)));
    // Qt hands its native objects out untyped; their type is fixed by the
    // graphics API checked above.
    self->device_ = static_cast<ID3D11Device*>(
        renderer->getResource(&window, QSGRendererInterface::DeviceResource));
    self->context_ = static_cast<ID3D11DeviceContext*>(
        renderer->getResource(&window, QSGRendererInterface::DeviceContextResource));
    if (!self->device_ || !self->context_) {
        error = QStringLiteral("Qt Quick did not hand out its Direct3D 11 device");
        return nullptr;
    }

    const mpv::MpvApi& api = self->handle_->api();
    mpv_d3d11_init_params init{self->device_.Get()};
    // mpv's parameter list is a C array of untyped values.
    std::array params{
        mpv_render_param{MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(MPV_RENDER_API_TYPE_D3D11)},
        mpv_render_param{MPV_RENDER_PARAM_D3D11_INIT_PARAMS, &init},
        mpv_render_param{MPV_RENDER_PARAM_INVALID, nullptr},
    };
    const int created = api.renderContextCreate(&self->render_, self->handle_->get(), params.data());
    if (created < 0) {
        self->render_ = nullptr;
        error = QStringLiteral("mpv refused the Direct3D 11 device: %1")
                    .arg(QString::fromUtf8(api.errorString(created)));
        return nullptr;
    }
    api.renderContextSetUpdateCallback(
        self->render_,
        [](void* context) { static_cast<RepaintRelay*>(context)->request(); },
        self->relay_.get());
    return self;
}

D3D11VideoRenderer::D3D11VideoRenderer(QQuickWindow& window,
                                       std::shared_ptr<mpv::MpvHandle> handle,
                                       std::shared_ptr<RepaintRelay> relay)
    : window_(window), handle_(std::move(handle)), relay_(std::move(relay)) {}

D3D11VideoRenderer::~D3D11VideoRenderer() {
    if (render_ != nullptr) {
        // After this returns mpv calls neither the update callback nor the
        // device, so the relay and the device can go.
        handle_->api().renderContextFree(render_);
    }
}

QSGTexture* D3D11VideoRenderer::prepare(QSize pixelSize) {
    if (!error_.isEmpty() || render_ == nullptr) {
        return nullptr;
    }
    const QSize size = pixelSize.expandedTo(QSize(1, 1));
    if (!texture_ || size != size_) {
        if (!createTexture(size)) {
            return nullptr;
        }
    }
    pending_ = true;
    return sceneTexture_.get();
}

bool D3D11VideoRenderer::createTexture(QSize pixelSize) {
    D3D11_TEXTURE2D_DESC description{};
    description.Width = static_cast<UINT>(pixelSize.width());
    description.Height = static_cast<UINT>(pixelSize.height());
    description.MipLevels = 1;
    description.ArraySize = 1;
    description.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    description.SampleDesc.Count = 1;
    description.Usage = D3D11_USAGE_DEFAULT;
    description.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> created;
    if (const HRESULT result = device_->CreateTexture2D(&description, nullptr, &created);
        FAILED(result)) {
        error_ = QStringLiteral("no %1x%2 video texture (%3)")
                     .arg(pixelSize.width())
                     .arg(pixelSize.height())
                     .arg(hresultText(result));
        qCWarning(lcVideo).noquote() << error_;
        return false;
    }
    // Wrapped, not copied: the scene graph samples mpv's texture directly.
    auto* const rhi = static_cast<QRhi*>(
        window_.rendererInterface()->getResource(&window_, QSGRendererInterface::RhiResource));
    std::unique_ptr<QRhiTexture> wrapped(
        rhi != nullptr ? rhi->newTexture(QRhiTexture::RGBA8, pixelSize) : nullptr);
    if (!wrapped ||
        !wrapped->createFrom({static_cast<quint64>(reinterpret_cast<quintptr>(created.Get())), 0})) {
        error_ = QStringLiteral("Qt Quick could not use the video texture");
        qCWarning(lcVideo).noquote() << error_;
        return false;
    }
    // The scene graph texture takes the QRhiTexture; the native texture it
    // wraps stays alive through `texture_` until both are replaced.
    sceneTexture_.reset(
        window_.createTextureFromRhiTexture(wrapped.release(), QQuickWindow::TextureIsOpaque));
    texture_ = created;
    size_ = pixelSize;
    return true;
}

void D3D11VideoRenderer::render() {
    if (!pending_ || render_ == nullptr || !texture_) {
        return;
    }
    pending_ = false;
    window_.beginExternalCommands();
    // mpv expects the pipeline at its defaults and leaves its own state
    // bound; Qt sets all of its state again after endExternalCommands().
    context_->ClearState();
    mpv_d3d11_fbo target{texture_.Get()};
    std::array params{
        mpv_render_param{MPV_RENDER_PARAM_D3D11_FBO, &target},
        mpv_render_param{MPV_RENDER_PARAM_INVALID, nullptr},
    };
    rendered_ = handle_->api().renderContextRender(render_, params.data()) >= 0;
    context_->ClearState();
    window_.endExternalCommands();
}

void D3D11VideoRenderer::frameSwapped() {
    if (render_ != nullptr && rendered_) {
        handle_->api().renderContextReportSwap(render_);
    }
    rendered_ = false;
}

std::unique_ptr<VideoRenderer> createVideoRenderer(QQuickWindow& window,
                                                   std::shared_ptr<mpv::MpvHandle> handle,
                                                   std::shared_ptr<RepaintRelay> relay,
                                                   QString& unsupported) {
    return D3D11VideoRenderer::create(window, std::move(handle), std::move(relay), unsupported);
}

}  // namespace halo::video
