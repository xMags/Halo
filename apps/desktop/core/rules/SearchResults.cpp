#include "rules/SearchResults.h"

#include "api/Json.h"

#include <QHash>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <vector>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;
using Option = QRegularExpression::PatternOption;

constexpr int kExactName = 0;
/// The relevance of a name that begins with what was typed, mid-word.
constexpr int kBeginsWithQuery = 2;

/// JavaScript's truthiness, for the fields the merge rules test.
bool truthy(const QJsonValue& value) {
    switch (value.type()) {
    case QJsonValue::Bool:
        return value.toBool();
    case QJsonValue::Double:
        return value.toDouble() != 0.0 && !std::isnan(value.toDouble());
    case QJsonValue::String:
        return !value.toString().isEmpty();
    case QJsonValue::Array:
    case QJsonValue::Object:
        return true;
    case QJsonValue::Null:
    case QJsonValue::Undefined:
        break;
    }
    return false;
}

QString textOf(const QJsonObject& meta, const QString& key) {
    return json::optionalString(meta, key).value_or(QString());
}

/// Short forms titles and people use for the same word; "Dr. Strange" is
/// "Doctor Strange".
QString spelledOut(const QString& word) {
    if (word == u"dr"_s) {
        return u"doctor"_s;
    }
    if (word == u"mr"_s) {
        return u"mister"_s;
    }
    if (word == u"vs"_s) {
        return u"versus"_s;
    }
    return word;
}

/// A name or query as plain words: folded, punctuation as spaces, short
/// forms spelled out.
QStringList plainWords(const QString& text) {
    static const QRegularExpression separators(u"[^\\p{L}\\p{N}]+"_s,
                                               QRegularExpression::UseUnicodePropertiesOption);
    QStringList words;
    for (const QString& word : foldedText(text).split(separators, Qt::SkipEmptyParts)) {
        words.append(spelledOut(word));
    }
    return words;
}

bool isMetahubPoster(const QString& poster) {
    static const QRegularExpression pattern(u"^https://[a-z0-9-]+\\.metahub\\.space/"_s);
    return !poster.isEmpty() && pattern.match(poster).hasMatch();
}

}  // namespace

QString metaKey(const QJsonObject& meta) {
    return textOf(meta, u"type"_s) + u':' + textOf(meta, u"id"_s);
}

QJsonArray uniqueMetas(const QJsonArray& metas) {
    QSet<QString> seen;
    QJsonArray unique;
    for (const QJsonValue& value : metas) {
        const QString key = metaKey(value.toObject());
        if (seen.contains(key)) {
            continue;
        }
        seen.insert(key);
        unique.append(value);
    }
    return unique;
}

QString foldedText(const QString& text) {
    const QString decomposed = text.normalized(QString::NormalizationForm_D);
    QString folded;
    folded.reserve(decomposed.size());
    for (qsizetype index = 0; index < decomposed.size(); ++index) {
        char32_t code = decomposed[index].unicode();
        qsizetype length = 1;
        if (QChar::isHighSurrogate(code) && index + 1 < decomposed.size() &&
            decomposed[index + 1].isLowSurrogate()) {
            code = QChar::surrogateToUcs4(decomposed[index], decomposed[index + 1]);
            length = 2;
        }
        const QChar::Category category = QChar::category(code);
        if (category != QChar::Mark_NonSpacing && category != QChar::Mark_SpacingCombining &&
            category != QChar::Mark_Enclosing) {
            folded.append(QStringView(decomposed).mid(index, length));
        }
        index += length - 1;
    }
    return folded.toLower();
}

int nameRelevance(const QString& name, const QString& query) {
    const QStringList wanted = plainWords(query);
    if (wanted.isEmpty()) {
        return kExactName;
    }
    const QStringList words = plainWords(name);
    const QString joined = words.join(u' ');
    const QString phrase = wanted.join(u' ');
    if (joined == phrase) {
        return kExactName;
    }
    if (joined.startsWith(phrase + u' ')) {
        return 1;
    }
    if (joined.startsWith(phrase)) {
        return kBeginsWithQuery;
    }
    if (std::ranges::all_of(wanted,
                            [&words](const QString& word) { return words.contains(word); })) {
        return 3;
    }
    if (std::ranges::all_of(wanted,
                            [&joined](const QString& word) { return joined.contains(word); })) {
        return 4;
    }
    if (std::ranges::any_of(wanted,
                            [&joined](const QString& word) { return joined.contains(word); })) {
        return 5;
    }
    return 6;
}

QJsonArray byRelevance(const QJsonArray& metas, const QString& query) {
    struct Entry {
        QJsonValue meta;
        int relevance;
    };
    std::vector<Entry> entries;
    entries.reserve(static_cast<std::size_t>(metas.size()));
    for (const QJsonValue& meta : metas) {
        entries.push_back({meta, nameRelevance(textOf(meta.toObject(), u"name"_s), query)});
    }
    std::ranges::stable_sort(entries, {}, &Entry::relevance);
    QJsonArray sorted;
    for (const Entry& entry : entries) {
        sorted.append(entry.meta);
    }
    return sorted;
}

bool isImdbId(const QString& id) {
    static const QRegularExpression pattern(u"^tt[0-9]+\\z"_s);
    return pattern.match(id).hasMatch();
}

bool isProductCodeName(const QString& name) {
    static const QRegularExpression pattern(u"^[A-Z]{2,6}-[0-9]{3,5}\\b"_s);
    return pattern.match(name).hasMatch();
}

std::optional<QString> releaseYear(const std::optional<QString>& releaseInfo) {
    if (!releaseInfo.has_value()) {
        return std::nullopt;
    }
    static const QRegularExpression pattern(u"[0-9]{4}"_s);
    const QRegularExpressionMatch match = pattern.match(*releaseInfo);
    if (!match.hasMatch()) {
        return std::nullopt;
    }
    return match.captured(0);
}

QStringList titleIdentities(const QJsonObject& meta) {
    const QString type = textOf(meta, u"type"_s);
    const QString id = textOf(meta, u"id"_s);
    QStringList identities{metaKey(meta)};
    // The surest one when it is there: Cinemeta's id is the IMDb id, and the
    // TMDB add-on sends it beside its own.
    const QString imdbId = isImdbId(id) ? id : textOf(meta, u"imdb_id"_s);
    if (isImdbId(imdbId)) {
        identities.append(u"%1|imdb|%2"_s.arg(type, imdbId));
    }
    const std::optional<QString> year = releaseYear(json::optionalString(meta, u"releaseInfo"_s));
    static const QRegularExpression notLettersOrDigits(
        u"[^\\p{L}\\p{N}]+"_s, QRegularExpression::UseUnicodePropertiesOption);
    QString name = foldedText(textOf(meta, u"name"_s));
    name.remove(notLettersOrDigits);
    if (year.has_value() && !name.isEmpty()) {
        identities.append(u"%1|%2|%3"_s.arg(type, name, *year));
    }
    return identities;
}

QJsonObject withYearOutOfName(QJsonObject meta) {
    static const QRegularExpression pattern(u"^(.*\\S)\\s*\\(([0-9]{4})\\)\\z"_s,
                                            QRegularExpression::UseUnicodePropertiesOption);
    const QRegularExpressionMatch match = pattern.match(textOf(meta, u"name"_s));
    if (!match.hasMatch()) {
        return meta;
    }
    meta.insert(u"name"_s, match.captured(1));
    if (!releaseYear(json::optionalString(meta, u"releaseInfo"_s)).has_value()) {
        meta.insert(u"releaseInfo"_s, match.captured(2));
    }
    return meta;
}

bool hasNoPoster(const QJsonObject& meta) {
    static const QRegularExpression fileNameEntry(u"^mf[0-9]+\\z"_s);
    // The TMDB add-on's link built from a missing image: `.../t/p/w500null`.
    static const QRegularExpression missingImage(u"/t/p/[a-z0-9]+null\\z"_s,
                                                 QRegularExpression::CaseInsensitiveOption);
    // The poster an add-on made for one of its own `mf...` entries: not artwork
    // but a card it draws with the entry's name on it.
    static const QRegularExpression generated(u"/poster/[a-z]+/mf[0-9]+\\.[a-z]+(\\?.*)?\\z"_s,
                                              QRegularExpression::CaseInsensitiveOption);
    const std::optional<QString> id = json::optionalString(meta, u"id"_s);
    if (id.has_value() && fileNameEntry.match(*id).hasMatch()) {
        return true;
    }
    const QString poster = textOf(meta, u"poster"_s);
    return poster.isEmpty() || missingImage.match(poster).hasMatch() ||
           generated.match(poster).hasMatch();
}

QJsonObject fillMissingDetails(QJsonObject kept, const QJsonObject& other) {
    // A copy whose poster is known not to load has no poster at all.
    const bool otherHasNone = hasNoPoster(other) || other.value(u"posterMissing"_s) == true;
    const bool keptHasNone = hasNoPoster(kept) || isMetahubPoster(textOf(kept, u"poster"_s)) ||
                             kept.value(u"posterMissing"_s) == true;
    const QJsonValue poster =
        keptHasNone && !otherHasNone ? other.value(u"poster"_s) : kept.value(u"poster"_s);
    if (truthy(poster)) {
        kept.insert(u"poster"_s, poster);
    }
    for (const QString& key : {u"imdbRating"_s, u"releaseInfo"_s, u"description"_s}) {
        if (!truthy(kept.value(key)) && truthy(other.value(key))) {
            kept.insert(key, other.value(key));
        }
    }
    if (!otherHasNone && truthy(kept.value(u"posterMissing"_s))) {
        kept.remove(u"posterMissing"_s);
    }
    return kept;
}

QJsonObject mergeCopies(const QJsonObject& kept, const QJsonObject& other) {
    return isImdbId(textOf(kept, u"id"_s)) || !isImdbId(textOf(other, u"id"_s))
               ? fillMissingDetails(kept, other)
               : fillMissingDetails(other, kept);
}

}  // namespace halo::core
