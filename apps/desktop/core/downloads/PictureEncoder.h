#pragma once

#include "downloads/DownloadTypes.h"

#include <QByteArray>
#include <QByteArrayView>

#include <optional>

namespace halo::core::downloads {

/// Turns picture bytes fetched from the network into the bytes saved beside
/// a finished video. The bytes are untrusted: an encoder decodes them, scales
/// them down to the widest a card draws (a logo 800 px, the art 1280 px),
/// and encodes them afresh (a logo as PNG, keeping its transparency; the art
/// as JPEG), so what is saved is never what was received. Nothing when the
/// bytes are not a picture.
///
/// Called on the download engine's thread; an implementation must not touch
/// anything that belongs to the GUI thread.
class PictureEncoder {
public:
    PictureEncoder() = default;
    PictureEncoder(const PictureEncoder&) = delete;
    PictureEncoder& operator=(const PictureEncoder&) = delete;
    virtual ~PictureEncoder() = default;

    [[nodiscard]] virtual std::optional<QByteArray> reencode(QByteArrayView bytes,
                                                             SidecarKind kind) const = 0;
};

}  // namespace halo::core::downloads
