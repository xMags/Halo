#pragma once

#include "render/VideoRenderer.h"

#include <QSize>
#include <QString>

#include <d3d11.h>
#include <wrl/client.h>

#include <memory>

struct mpv_render_context;

namespace halo::video {

/// mpv's D3D11 render API on Qt Quick's own device: mpv draws each frame
/// into a texture this object owns, which the scene graph samples without a
/// copy. Render thread only (see `VideoRenderer`).
class D3D11VideoRenderer final : public VideoRenderer {
public:
    /// Null, with `error` filled, when the window does not render with
    /// Direct3D 11 or mpv refuses the device.
    [[nodiscard]] static std::unique_ptr<D3D11VideoRenderer> create(
        QQuickWindow& window, std::shared_ptr<mpv::MpvHandle> handle,
        std::shared_ptr<RepaintRelay> relay, QString& error);

    ~D3D11VideoRenderer() override;
    D3D11VideoRenderer(const D3D11VideoRenderer&) = delete;
    D3D11VideoRenderer& operator=(const D3D11VideoRenderer&) = delete;

    QSGTexture* prepare(QSize pixelSize) override;
    void render() override;
    void frameSwapped() override;
    [[nodiscard]] QString error() const override { return error_; }
    [[nodiscard]] VideoOutput output() const override { return output_; }

private:
    D3D11VideoRenderer(QQuickWindow& window, std::shared_ptr<mpv::MpvHandle> handle,
                       std::shared_ptr<RepaintRelay> relay);
    bool createTexture(QSize pixelSize);
    /// Reads the swapchain's format and HDR levels; on a change, tells mpv
    /// what to draw for and drops the texture so the next one matches.
    void followOutput();
    void setPropertyAsync(const char* name, const QByteArray& value);

    QQuickWindow& window_;
    std::shared_ptr<mpv::MpvHandle> handle_;
    // Kept alive while mpv may still call it: until the context is freed.
    std::shared_ptr<RepaintRelay> relay_;
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture_;
    std::unique_ptr<QSGTexture> sceneTexture_;
    mpv_render_context* render_ = nullptr;
    QSize size_;
    QString error_;
    VideoOutput output_;
    bool outputKnown_ = false;
    bool pending_ = false;
    bool rendered_ = false;
};

}  // namespace halo::video
