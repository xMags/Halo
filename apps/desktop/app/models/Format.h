#pragma once

#include "browse/DetailFacts.h"

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

namespace halo::app {

/// How the app writes things it shows in several places, for QML.
class Format : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    /// `S2 E4` for the tag `S02E04`; anything else unchanged
    /// (`core::episodeLabel`).
    Q_INVOKABLE [[nodiscard]] static QString episodeLabel(const QString& tag) {
        return core::episodeLabel(tag);
    }
};

}  // namespace halo::app
