#include "browse/SimilarTitles.h"

#include <QJsonArray>
#include <QJsonObject>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

bool contains(const QJsonArray& values, const QString& text) {
    for (const QJsonValue& value : values) {
        if (value.toString() == text) {
            return true;
        }
    }
    return false;
}

/// Whether a catalog can be asked for this one genre with nothing else required.
bool acceptsGenreAlone(const QJsonObject& catalog, const QString& genre) {
    const QJsonArray extras = catalog.value(u"extra"_s).toArray();
    QJsonObject declared;
    bool hasDeclared = false;
    for (const QJsonValue& extra : extras) {
        if (extra.toObject().value(u"name"_s).toString() == u"genre"_s) {
            declared = extra.toObject();
            hasDeclared = true;
            break;
        }
    }
    const bool legacy = contains(catalog.value(u"extraSupported"_s).toArray(), u"genre"_s);
    if (!hasDeclared && !legacy) {
        return false;
    }
    // A catalog that lists its genres only answers for those.
    const QJsonArray options = declared.value(u"options"_s).toArray();
    if (!options.isEmpty() && !contains(options, genre)) {
        return false;
    }
    for (const QJsonValue& extra : extras) {
        const QJsonObject entry = extra.toObject();
        if (entry.value(u"isRequired"_s).toBool() &&
            entry.value(u"name"_s).toString() != u"genre"_s) {
            return false;
        }
    }
    for (const QJsonValue& name : catalog.value(u"extraRequired"_s).toArray()) {
        if (name.toString() != u"genre"_s) {
            return false;
        }
    }
    return true;
}

}  // namespace

std::optional<GenreCatalog> pickGenreCatalog(const QList<AddonEntry>& addons, const QString& type,
                                             const QStringList& genres) {
    for (const QString& genre : genres) {
        for (const AddonEntry& addon : addons) {
            for (const QJsonValue& value : addon.manifest.value(u"catalogs"_s).toArray()) {
                const QJsonObject catalog = value.toObject();
                if (catalog.value(u"type"_s).toString() == type &&
                    acceptsGenreAlone(catalog, genre)) {
                    return GenreCatalog{addon.id, addon.manifest.value(u"name"_s).toString(),
                                        catalog.value(u"id"_s).toString(), genre};
                }
            }
        }
    }
    return std::nullopt;
}

}  // namespace halo::core
