#include "render/VideoRenderer.h"

#include "mpv/MpvHandle.h"
#include "render/RepaintRelay.h"

namespace halo::video {

std::unique_ptr<VideoRenderer> createVideoRenderer(QQuickWindow& /*window*/,
                                                   std::shared_ptr<mpv::MpvHandle> /*handle*/,
                                                   std::shared_ptr<RepaintRelay> /*relay*/,
                                                   QString& unsupported) {
    unsupported = QStringLiteral("no video renderer for this platform yet");
    return nullptr;
}

}  // namespace halo::video
