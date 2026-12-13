#include "addons/AddonSummary.h"

#include <QJsonArray>
#include <QJsonValue>
#include <QSet>

#include <array>

namespace halo::core::addons {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// A resource is a name, or an object naming it.
QString resourceName(const QJsonValue& resource) {
    if (resource.isString()) {
        return resource.toString();
    }
    return resource.toObject().value(u"name"_s).toString();
}

/// A catalog Home can show as a row: nothing it must be asked with.
bool browsable(const QJsonObject& catalog) {
    if (!catalog.value(u"extraRequired"_s).toArray().isEmpty()) {
        return false;
    }
    for (const QJsonValue& extra : catalog.value(u"extra"_s).toArray()) {
        if (extra.toObject().value(u"isRequired"_s).toBool()) {
            return false;
        }
    }
    return true;
}

QString typeWord(const QString& type) {
    if (type == u"movie"_s) {
        return u"movies"_s;
    }
    if (type == u"series"_s) {
        return u"series"_s;
    }
    if (type == u"anime"_s) {
        return u"anime"_s;
    }
    if (type == u"tv"_s || type == u"channel"_s) {
        return u"TV"_s;
    }
    return QString();
}

/// "Movies", "Movies and series", "Movies, series and anime"; "and more"
/// for any type that has no word of its own.
QString forLineOf(const QJsonArray& types) {
    QStringList words;
    bool more = false;
    for (const QJsonValue& value : types) {
        const QString word = typeWord(value.toString().trimmed().toLower());
        if (word.isEmpty()) {
            more = true;
        } else if (!words.contains(word)) {
            words.append(word);
        }
    }
    if (words.isEmpty()) {
        return QString();
    }
    if (more) {
        words.append(u"more"_s);
    }
    QString line = words.size() == 1 ? words.first()
                                     : words.mid(0, words.size() - 1).join(u", "_s) + u" and "_s +
                                           words.last();
    line[0] = line[0].toUpper();
    return line;
}

}  // namespace

AddonSummary summarizeAddon(const QJsonObject& manifest) {
    AddonSummary summary;
    QSet<QString> resources;
    for (const QJsonValue& resource : manifest.value(u"resources"_s).toArray()) {
        resources.insert(resourceName(resource));
    }
    const QJsonArray catalogs = manifest.value(u"catalogs"_s).toArray();
    QSet<QString> seen;
    for (const QJsonValue& value : catalogs) {
        const QJsonObject catalog = value.toObject();
        if (!browsable(catalog)) {
            continue;
        }
        ++summary.catalogCount;
        const QString name = catalog.value(u"name"_s).toString().simplified();
        if (!name.isEmpty() && !seen.contains(name.toLower())) {
            seen.insert(name.toLower());
            summary.catalogNames.append(name);
        }
    }
    if (summary.catalogCount > 0) {
        resources.insert(u"catalog"_s);
    }
    static constexpr std::array kOrder{u"catalog", u"meta", u"stream", u"subtitles"};
    for (const char16_t* kind : kOrder) {
        const QString name = QString::fromUtf16(kind);
        // A catalog resource with nothing to browse adds no rows.
        if (name == u"catalog"_s && summary.catalogCount == 0) {
            continue;
        }
        if (resources.contains(name)) {
            summary.kinds.append(name);
        }
    }
    summary.forLine = forLineOf(manifest.value(u"types"_s).toArray());
    return summary;
}

}  // namespace halo::core::addons
