#pragma once

#include <QSize>
#include <QString>

#include <memory>

class QQuickWindow;
class QSGTexture;

namespace halo::mpv {
class MpvHandle;
}

namespace halo::video {

class RepaintRelay;

/// Draws mpv's frames into a texture for one window's scene graph, through
/// the graphics API that window renders with.
///
/// Render thread only: made, used and destroyed with the item's scene graph
/// node, which Qt deletes before it releases its graphics device. Owns its
/// mpv render context and frees it in the destructor, after which mpv calls
/// nothing more.
class VideoRenderer {
public:
    virtual ~VideoRenderer() = default;

    /// During the scene graph's sync (GUI thread blocked): makes sure there
    /// is a texture of `pixelSize` to draw into. Returns the scene graph
    /// texture that shows it (owned by the renderer, valid until the next
    /// `prepare`), or null when nothing can be drawn; `error()` then says
    /// why, and later calls keep returning null.
    virtual QSGTexture* prepare(QSize pixelSize) = 0;

    /// Before the frame is recorded: has mpv draw its current frame into the
    /// texture.
    virtual void render() = 0;

    /// After the frame reached the screen: tells mpv, for its frame timing.
    virtual void frameSwapped() = 0;

    [[nodiscard]] virtual QString error() const = 0;
};

/// A renderer for `window`'s graphics API, or null when there is none for it
/// (`unsupported` then says which). Render thread.
[[nodiscard]] std::unique_ptr<VideoRenderer> createVideoRenderer(
    QQuickWindow& window, std::shared_ptr<mpv::MpvHandle> handle,
    std::shared_ptr<RepaintRelay> relay, QString& unsupported);

}  // namespace halo::video
