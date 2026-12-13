#pragma once

#include "downloads/PictureEncoder.h"

namespace halo::app {

/// Re-encodes the pictures saved beside finished videos with Qt's image
/// readers: a logo as PNG at most 800 px wide, the art as JPEG at most
/// 1280 px wide. Stateless, so safe on the download engine's thread.
class SidecarPictures final : public core::downloads::PictureEncoder {
public:
    [[nodiscard]] std::optional<QByteArray> reencode(
        QByteArrayView bytes, core::downloads::SidecarKind kind) const override;
};

}  // namespace halo::app
