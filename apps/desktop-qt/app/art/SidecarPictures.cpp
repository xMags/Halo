#include "art/SidecarPictures.h"

#include <QBuffer>
#include <QImage>
#include <QImageReader>

namespace halo::app {

namespace {

constexpr int kLogoMaximumWidth = 800;
constexpr int kArtMaximumWidth = 1280;
/// Larger than any real logo or backdrop: a picture claiming more is refused
/// before it is decoded into memory.
constexpr int kLargestSide = 8192;
constexpr int kArtQuality = 88;

}  // namespace

std::optional<QByteArray> SidecarPictures::reencode(QByteArrayView bytes,
                                                    core::downloads::SidecarKind kind) const {
    QByteArray copy = bytes.toByteArray();
    QBuffer input(&copy);
    if (!input.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    QImageReader reader(&input);
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    if (!size.isValid() || size.width() > kLargestSide || size.height() > kLargestSide) {
        return std::nullopt;
    }
    QImage image = reader.read();
    if (image.isNull() || image.width() <= 0 || image.height() <= 0) {
        return std::nullopt;
    }
    const bool logo = kind == core::downloads::SidecarKind::Logo;
    const int limit = logo ? kLogoMaximumWidth : kArtMaximumWidth;
    if (image.width() > limit) {
        image = image.scaledToWidth(limit, Qt::SmoothTransformation);
    }
    // The logo keeps its transparency; the art is opaque, as JPEG must be.
    if (!logo) {
        image = image.convertToFormat(QImage::Format_RGB32);
    }
    QByteArray encoded;
    QBuffer output(&encoded);
    if (!output.open(QIODevice::WriteOnly) ||
        !image.save(&output, logo ? "PNG" : "JPG", logo ? -1 : kArtQuality)) {
        return std::nullopt;
    }
    return encoded;
}

}  // namespace halo::app
