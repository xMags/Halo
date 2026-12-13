#pragma once

#include <QByteArray>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

#ifndef HALO_VECTORS_DIR
#error "HALO_VECTORS_DIR must name packages/core/test/vectors"
#endif

namespace halo::testing {

/// The shared rule vectors (`packages/core/test/vectors/<fileName>`), which
/// the TypeScript tests read too. An empty object when unreadable, which
/// fails the calling test on its first lookup.
inline QJsonObject loadVectors(const QString& fileName) {
    QFile file(QStringLiteral(HALO_VECTORS_DIR "/") + fileName);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QJsonDocument::fromJson(file.readAll()).object();
}

}  // namespace halo::testing
