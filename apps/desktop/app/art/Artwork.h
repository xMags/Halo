#pragma once

#include "art/ArtworkUrl.h"

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

namespace halo::app {

/// The artwork URL rules of `core/art/ArtworkUrl.h`, for QML.
class Artwork : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool exact READ exact CONSTANT FINAL)

public:
    using QObject::QObject;

    /// Whether artwork is drawn by the UI's picture shaders, straight from
    /// its own pixels, rather than through a layer that samples it a second
    /// time and softens it at a fractional scale. True where `ui/CMakeLists.txt`
    /// builds those shaders; keep the two in step.
    [[nodiscard]] static constexpr bool exact() noexcept {
#if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
        return true;
#else
        return false;
#endif
    }

    Q_INVOKABLE [[nodiscard]] static QString cardUrl(const QString& url, int width = 500) {
        return core::cardArtworkUrl(url, width);
    }
    Q_INVOKABLE [[nodiscard]] static QString metahubPoster(const QString& id) {
        return core::metahubPosterUrl(id);
    }
    Q_INVOKABLE [[nodiscard]] static QString metahubLogo(const QString& id) {
        return core::metahubLogoUrl(id);
    }
};

}  // namespace halo::app
