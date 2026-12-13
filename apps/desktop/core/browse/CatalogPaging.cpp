#include "browse/CatalogPaging.h"

#include "api/Json.h"
#include "rules/SearchResults.h"
#include "subtitles/Languages.h"

#include <QSet>

#include <algorithm>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// How many known languages an option list must hold to count as a language choice.
constexpr int kMinimumKnown = 5;

QJsonObject genreExtra(const QJsonObject& catalog) {
    for (const QJsonValue& extra : catalog.value(u"extra"_s).toArray()) {
        if (extra.toObject().value(u"name"_s).toString() == u"genre"_s) {
            return extra.toObject();
        }
    }
    return {};
}

}  // namespace

bool supportsSkip(const QJsonObject& manifestCatalog) {
    for (const QJsonValue& extra : manifestCatalog.value(u"extra"_s).toArray()) {
        if (extra.toObject().value(u"name"_s).toString() == u"skip"_s) {
            return true;
        }
    }
    for (const QJsonValue& name : manifestCatalog.value(u"extraSupported"_s).toArray()) {
        if (name.toString() == u"skip"_s) {
            return true;
        }
    }
    return false;
}

QJsonArray newTitles(const QJsonArray& shown, const QJsonArray& page,
                     const std::function<bool(const QJsonObject&)>& keep) {
    QSet<QString> seen;
    for (const QJsonValue& meta : shown) {
        seen.insert(metaKey(meta.toObject()));
    }
    QJsonArray added;
    for (const QJsonValue& value : page) {
        const QJsonObject meta = value.toObject();
        const QString key = metaKey(meta);
        if (seen.contains(key) || !keep(meta)) {
            continue;
        }
        seen.insert(key);
        added.append(value);
    }
    return added;
}

bool hasMorePages(const QJsonArray& received, const QJsonArray& page) {
    if (page.isEmpty()) {
        return false;
    }
    QSet<QString> seen;
    for (const QJsonValue& meta : received) {
        seen.insert(metaKey(meta.toObject()));
    }
    return std::ranges::any_of(
        page, [&seen](const QJsonValue& meta) { return !seen.contains(metaKey(meta.toObject())); });
}

QStringList languageChoices(const QJsonObject& manifestCatalog) {
    const QJsonObject genre = genreExtra(manifestCatalog);
    if (genre.isEmpty() || genre.value(u"isRequired"_s) == true) {
        return {};
    }
    static const QSet<QString> known = [] {
        QSet<QString> labels;
        for (const LanguageOption& option : languageOptions()) {
            labels.insert(option.label.toLower());
        }
        return labels;
    }();
    QStringList options;
    int knownCount = 0;
    for (const QJsonValue& option : genre.value(u"options"_s).toArray()) {
        options.append(option.toString());
        knownCount += known.contains(option.toString().trimmed().toLower()) ? 1 : 0;
    }
    return knownCount >= kMinimumKnown ? options : QStringList();
}

QMap<QString, QString> catalogExtra(const QJsonObject& manifestCatalog, const QString& preferred) {
    const QStringList choices = languageChoices(manifestCatalog);
    if (!choices.isEmpty() && !preferred.isEmpty() && choices.contains(preferred)) {
        return {{u"genre"_s, preferred}};
    }
    return {};
}

}  // namespace halo::core
