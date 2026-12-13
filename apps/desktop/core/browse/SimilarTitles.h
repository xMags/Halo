#pragma once

#include "api/Types.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace halo::core {

/// Where a title page's "More like this" shelf comes from.
struct GenreCatalog {
    QString addonId;
    QString addonName;
    QString catalogId;
    QString genre;

    friend bool operator==(const GenreCatalog&, const GenreCatalog&) = default;
};

/// The first catalog, in resolution order, that lists titles of `type` by the
/// title's own genre: its leading genre if any add-on can filter by it, else
/// the next one. A catalog that lists its genres only answers for those, and
/// one that needs another extra as well cannot be asked by genre alone. The
/// same rule as the retired Tauri client's `src/browse/similarTitles.ts`.
[[nodiscard]] std::optional<GenreCatalog> pickGenreCatalog(const QList<AddonEntry>& addons,
                                                           const QString& type,
                                                           const QStringList& genres);

}  // namespace halo::core
