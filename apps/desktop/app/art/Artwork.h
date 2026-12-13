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

public:
    using QObject::QObject;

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
