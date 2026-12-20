#include "addons/TurnedOffAddons.h"

#include <QJsonArray>

namespace halo::core::addons {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// The saved ids in their saved order, strings only.
QStringList savedIds(const QJsonObject& settings) {
    QStringList ids;
    for (const QJsonValue& value : settings.value(kDisabledAddonsKey).toArray()) {
        if (value.isString() && !ids.contains(value.toString())) {
            ids.append(value.toString());
        }
    }
    return ids;
}

}  // namespace

bool isAlwaysOn(const QJsonObject& manifest) {
    const QString id = manifest.value(u"id"_s).toString();
    return id == u"com.linvo.cinemeta"_s || id == u"org.stremio.opensubtitlesv3"_s;
}

QSet<QString> disabledAddonIds(const QJsonObject& settings) {
    const QStringList ids = savedIds(settings);
    return QSet<QString>(ids.cbegin(), ids.cend());
}

bool isTurnedOff(const QString& id, const QJsonObject& manifest, const QSet<QString>& disabled) {
    return disabled.contains(id) && !isAlwaysOn(manifest);
}

QJsonValue disabledAddonsWith(const QJsonObject& settings, const QString& addonId, bool disabled) {
    QStringList ids = savedIds(settings);
    ids.removeAll(addonId);
    if (disabled) {
        ids.append(addonId);
    }
    // The server refuses a longer list; the oldest ids are likely of add-ons long gone.
    if (ids.size() > kMaxDisabledAddons) {
        ids = ids.mid(ids.size() - kMaxDisabledAddons);
    }
    return ids.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(QJsonArray::fromStringList(ids));
}

}  // namespace halo::core::addons
