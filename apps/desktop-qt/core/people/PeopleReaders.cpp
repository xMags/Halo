#include "people/PeopleReaders.h"

#include <QJsonArray>
#include <QJsonValue>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

constexpr qsizetype kMaximumName = 200;
constexpr qsizetype kMaximumBiography = 2000;
constexpr qsizetype kMaximumImageUrl = 300;
/// The largest integer a JSON number holds exactly (JavaScript's safe range).
constexpr double kLargestSafeInteger = 9007199254740991.0;
const QString kTmdbImagePrefix = u"https://image.tmdb.org/t/p/"_s;

/// C0 and C1 control characters, as the TypeScript `CONTROL` class.
bool isControl(char32_t unit) {
    return unit <= 0x1f || (unit >= 0x7f && unit <= 0x9f);
}

/// Trimmed, control characters as spaces, refused rather than cut when
/// longer than the bound: a clipped name names someone else.
std::optional<QString> boundedText(const QJsonValue& value, qsizetype maximum = kMaximumName) {
    if (!value.isString()) {
        return std::nullopt;
    }
    QString text = value.toString().trimmed();
    if (text.isEmpty() || text.size() > maximum) {
        return std::nullopt;
    }
    for (QChar& unit : text) {
        if (isControl(unit.unicode())) {
            unit = u' ';
        }
    }
    return text;
}

/// Prose: line breaks kept, other control characters as spaces, cut (not
/// refused) at the bound, since a shortened biography still reads.
std::optional<QString> prose(const QJsonValue& value, qsizetype maximum) {
    if (!value.isString()) {
        return std::nullopt;
    }
    QString raw = value.toString().trimmed();
    raw.replace(u"\r\n"_s, u"\n"_s).replace(u'\r', u'\n');
    // Whole characters at a time, as the TypeScript loop goes: a pair of
    // surrogates is one, so the bound may be passed by one unit, cut below.
    QString text;
    for (qsizetype at = 0; at < raw.size() && text.size() < maximum; ++at) {
        const QChar unit = raw.at(at);
        if (unit.isHighSurrogate() && at + 1 < raw.size() && raw.at(at + 1).isLowSurrogate()) {
            text.append(unit);
            text.append(raw.at(++at));
        } else if (unit != u'\n' && isControl(unit.unicode())) {
            text.append(u' ');
        } else {
            text.append(unit);
        }
    }
    if (text.size() > maximum) {
        text.truncate(maximum);
    }
    if (!text.isEmpty() && text.back().isHighSurrogate()) {
        text.chop(1);
    }
    text = text.trimmed();
    return text.isEmpty() ? std::nullopt : std::optional(text);
}

/// A whole number above zero that a JSON number holds exactly; 0 otherwise.
qint64 safePositiveInteger(const QJsonValue& value) {
    if (!value.isDouble()) {
        return 0;
    }
    const double number = value.toDouble();
    if (!std::isfinite(number) || std::trunc(number) != number || number <= 0.0 ||
        number > kLargestSafeInteger) {
        return 0;
    }
    return static_cast<qint64>(number);
}

double popularityOf(const QJsonValue& value) {
    const double number = value.isDouble() ? value.toDouble() : 0.0;
    return std::isfinite(number) && number > 0.0 ? number : 0.0;
}

std::optional<QString> tmdbImage(const QJsonValue& value) {
    return value.isString() && isTmdbImageUrl(value.toString()) ? std::optional(value.toString())
                                                                 : std::nullopt;
}

std::optional<QString> imdbTitleId(const QJsonValue& value) {
    static const QRegularExpression pattern(u"^tt\\d{1,10}\\z"_s);
    return value.isString() && pattern.match(value.toString()).hasMatch()
               ? std::optional(value.toString())
               : std::nullopt;
}

std::optional<QString> titleType(const QJsonValue& value) {
    const QString type = value.toString();
    return value.isString() && (type == u"movie"_s || type == u"series"_s) ? std::optional(type)
                                                                           : std::nullopt;
}

std::optional<QString> yearOf(const QJsonValue& value) {
    static const QRegularExpression pattern(u"^\\d{4}\\z"_s);
    return value.isString() && pattern.match(value.toString()).hasMatch()
               ? std::optional(value.toString())
               : std::nullopt;
}

QString department(const QJsonValue& value) {
    const QString name = value.toString();
    return value.isString() &&
                   (name == u"Acting"_s || name == u"Directing"_s || name == u"Writing"_s)
               ? name
               : QString();
}

QStringList roles(const QJsonValue& value) {
    QStringList found;
    for (const QJsonValue& item : value.toArray()) {
        if (found.size() == 3) {
            break;
        }
        const QString role = item.toString();
        if (item.isString() &&
            (role == u"cast"_s || role == u"director"_s || role == u"writer"_s) &&
            !found.contains(role)) {
            found.append(role);
        }
    }
    return found;
}

std::optional<PersonSummary> summary(const QJsonValue& value) {
    if (!value.isObject()) {
        return std::nullopt;
    }
    const QJsonObject object = value.toObject();
    const qint64 tmdbId = safePositiveInteger(object.value(u"tmdbId"_s));
    const std::optional<QString> name = boundedText(object.value(u"name"_s));
    if (tmdbId == 0 || !name.has_value()) {
        return std::nullopt;
    }
    PersonSummary person;
    person.tmdbId = tmdbId;
    person.name = *name;
    person.knownFor = department(object.value(u"knownFor"_s));
    person.photo = tmdbImage(object.value(u"photo"_s));
    person.popularity = popularityOf(object.value(u"popularity"_s));
    for (const QJsonValue& title : object.value(u"knownForTitles"_s).toArray()) {
        if (person.knownForTitles.size() == kMaximumKnownForTitles) {
            break;
        }
        if (const std::optional<QString> text = boundedText(title); text.has_value()) {
            person.knownForTitles.append(*text);
        }
    }
    return person;
}

std::optional<PersonCredit> credit(const QJsonValue& value) {
    if (!value.isObject()) {
        return std::nullopt;
    }
    const QJsonObject object = value.toObject();
    const std::optional<QString> type = titleType(object.value(u"type"_s));
    const std::optional<QString> imdbId = imdbTitleId(object.value(u"imdbId"_s));
    const std::optional<QString> name = boundedText(object.value(u"name"_s));
    const QStringList held = roles(object.value(u"roles"_s));
    // Without an IMDb id it could be neither opened nor played; without a
    // role it would not belong on the page.
    if (!type.has_value() || !imdbId.has_value() || !name.has_value() || held.isEmpty()) {
        return std::nullopt;
    }
    PersonCredit entry;
    entry.type = *type;
    entry.imdbId = *imdbId;
    entry.tmdbId = safePositiveInteger(object.value(u"tmdbId"_s));
    entry.name = *name;
    entry.year = yearOf(object.value(u"year"_s));
    entry.poster = tmdbImage(object.value(u"poster"_s));
    entry.roles = held;
    entry.character = boundedText(object.value(u"character"_s));
    entry.popularity = popularityOf(object.value(u"popularity"_s));
    return entry;
}

}  // namespace

bool isTmdbImageUrl(const QString& url) {
    static const QRegularExpression plainPath(u"^[A-Za-z0-9/_.-]+\\z"_s);
    if (url.size() > kMaximumImageUrl || !url.startsWith(kTmdbImagePrefix)) {
        return false;
    }
    const QString path = url.mid(kTmdbImagePrefix.size());
    return !path.isEmpty() && !path.contains(u".."_s) && plainPath.match(path).hasMatch();
}

PeopleSearch readPeopleSearch(const QJsonObject& answer) {
    PeopleSearch search;
    QSet<qint64> seen;
    for (const QJsonValue& item : answer.value(u"people"_s).toArray()) {
        if (search.people.size() == kMaximumPeople) {
            break;
        }
        std::optional<PersonSummary> person = summary(item);
        if (person.has_value() && !seen.contains(person->tmdbId)) {
            seen.insert(person->tmdbId);
            search.people.append(std::move(*person));
        }
    }
    const std::optional<QString> corrected = boundedText(answer.value(u"corrected"_s));
    if (corrected.has_value() &&
        std::ranges::any_of(search.people, [&corrected](const PersonSummary& person) {
            return person.name == *corrected;
        })) {
        search.corrected = corrected;
    }
    return search;
}

std::optional<PersonDetail> readPerson(const QJsonObject& answer) {
    const QJsonValue personValue = answer.value(u"person"_s);
    if (!personValue.isObject()) {
        return std::nullopt;
    }
    const QJsonObject person = personValue.toObject();
    const qint64 tmdbId = safePositiveInteger(person.value(u"tmdbId"_s));
    const std::optional<QString> name = boundedText(person.value(u"name"_s));
    if (tmdbId == 0 || !name.has_value()) {
        return std::nullopt;
    }
    PersonDetail detail;
    detail.tmdbId = tmdbId;
    detail.name = *name;
    detail.photo = tmdbImage(person.value(u"photo"_s));
    detail.knownFor = department(person.value(u"knownFor"_s));
    detail.biography = prose(person.value(u"biography"_s), kMaximumBiography);
    detail.partial = answer.value(u"partial"_s).isBool() && answer.value(u"partial"_s).toBool();
    QSet<QString> seen;
    for (const QJsonValue& item : answer.value(u"credits"_s).toArray()) {
        if (detail.credits.size() == kMaximumCredits) {
            break;
        }
        std::optional<PersonCredit> entry = credit(item);
        if (!entry.has_value()) {
            continue;
        }
        const QString key = entry->type + u':' + entry->imdbId;
        if (!seen.contains(key)) {
            seen.insert(key);
            detail.credits.append(std::move(*entry));
        }
    }
    return detail;
}

}  // namespace halo::core
