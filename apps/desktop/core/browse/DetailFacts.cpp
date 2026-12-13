#include "browse/DetailFacts.h"

#include "api/Json.h"

#include <QDate>
#include <QDateTime>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <limits>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

QString text(const QJsonObject& object, const QString& key) {
    return json::optionalString(object, key).value_or(QString());
}

QStringList strings(const QJsonValue& value) {
    QStringList list;
    for (const QJsonValue& item : value.toArray()) {
        if (item.isString()) {
            list.append(item.toString());
        }
    }
    return list;
}

}  // namespace

std::optional<QString> episodeTag(std::optional<int> season, std::optional<int> episode) {
    if (!season.has_value() || !episode.has_value()) {
        return std::nullopt;
    }
    return u"S%1E%2"_s.arg(*season, 2, 10, QLatin1Char('0')).arg(*episode, 2, 10, QLatin1Char('0'));
}

QString episodeLabel(const QString& tag) {
    static const QRegularExpression pattern(QStringLiteral(R"(^S(\d{1,4})E(\d{1,5})\z)"));
    const QRegularExpressionMatch match = pattern.match(tag);
    if (!match.hasMatch()) {
        return tag;
    }
    return u"S%1 E%2"_s.arg(match.captured(1).toInt()).arg(match.captured(2).toInt());
}

QString videoIdTag(const QString& videoId, const QString& metaId) {
    const QString prefix = metaId + u':';
    if (!videoId.startsWith(prefix)) {
        return u"MOVIE"_s;
    }
    const QStringList parts = videoId.mid(prefix.size()).split(u':');
    static const QRegularExpression digits(u"^\\d+\\z"_s);
    if (parts.size() != 2 || !digits.match(parts[0]).hasMatch() ||
        !digits.match(parts[1]).hasMatch()) {
        return u"SERIES"_s;
    }
    return episodeTag(parts[0].toInt(), parts[1].toInt()).value_or(u"SERIES"_s);
}

std::optional<int> runtimeMinutes(const QString& runtime) {
    if (runtime.isEmpty()) {
        return std::nullopt;
    }
    const QString lower = runtime.toLower();
    static const QRegularExpression hours(u"(\\d+)\\s*(?:h|hr|hour)"_s);
    static const QRegularExpression minutes(u"(\\d+)\\s*(?:m|min)"_s);
    static const QRegularExpression bare(u"^\\s*(\\d{2,3})\\s*\\z"_s);
    const auto h = hours.match(lower);
    const auto m = minutes.match(lower);
    if (h.hasMatch() || m.hasMatch()) {
        // Read wide and bounded: a runtime such as "99999999h" names no
        // real length and must not overflow.
        bool hoursOk = true;
        bool minutesOk = true;
        const qint64 hourCount = h.hasMatch() ? h.captured(1).toLongLong(&hoursOk) : 0;
        const qint64 minuteCount = m.hasMatch() ? m.captured(1).toLongLong(&minutesOk) : 0;
        constexpr qint64 kLongest = std::numeric_limits<int>::max() / 60;
        if (!hoursOk || !minutesOk || hourCount > kLongest || minuteCount > kLongest) {
            return std::nullopt;
        }
        const qint64 total = hourCount * 60 + minuteCount;
        return total > 0 && total <= std::numeric_limits<int>::max()
                   ? std::optional(static_cast<int>(total))
                   : std::nullopt;
    }
    const auto plain = bare.match(lower);
    return plain.hasMatch() ? std::optional(plain.captured(1).toInt()) : std::nullopt;
}

std::optional<QString> formatRuntime(const QString& runtime) {
    if (runtime.isEmpty()) {
        return std::nullopt;
    }
    const std::optional<int> minutes = runtimeMinutes(runtime);
    if (!minutes.has_value() || *minutes <= 0) {
        return runtime;
    }
    const int hours = *minutes / 60;
    const int rest = *minutes % 60;
    if (hours == 0) {
        return u"%1 min"_s.arg(rest);
    }
    return rest == 0 ? u"%1 h"_s.arg(hours) : u"%1 h %2 min"_s.arg(hours).arg(rest);
}

namespace {

/// An ISO date or date-time as UTC. A bare date is UTC midnight, as a
/// JavaScript `Date` reads it, not local midnight.
std::optional<QDate> utcDate(const QString& released) {
    if (released.isEmpty()) {
        return std::nullopt;
    }
    const QDate bare = QDate::fromString(released, Qt::ISODate);
    if (bare.isValid()) {
        return bare;
    }
    QDateTime date = QDateTime::fromString(released, Qt::ISODateWithMs);
    if (!date.isValid()) {
        date = QDateTime::fromString(released, Qt::ISODate);
    }
    if (!date.isValid()) {
        return std::nullopt;
    }
    return date.toUTC().date();
}

}  // namespace

QString formatAirDate(const QString& released) {
    const std::optional<QDate> date = utcDate(released);
    if (!date) {
        return {};
    }
    return u"%1 %2 %3"_s.arg(QLocale::c().monthName(date->month(), QLocale::ShortFormat).toUpper())
        .arg(date->day(), 2, 10, QChar(u'0'))
        .arg(date->year());
}

QString airYear(const QString& released) {
    const std::optional<QDate> date = utcDate(released);
    return date ? QString::number(date->year()) : QString();
}

Availability summarizeAvailability(const QJsonArray& streams) {
    Availability summary;
    QSet<QString> languages;
    for (const QJsonValue& value : streams) {
        const QJsonObject stream = value.toObject();
        const StreamInfo info = parseStreamInfo(stream);
        const QString label = info.quality ? qualityTier(info.quality) : u"OTHER"_s;
        const int rank = qualityRank(info.quality);
        const Medal medal = medalFor(info.quality, std::nullopt);
        auto group = std::find_if(summary.groups.begin(), summary.groups.end(),
                                  [&label](const QualityGroup& g) { return g.label == label; });
        if (group != summary.groups.end()) {
            group->count += 1;
            if (rank < group->rank) {
                group->rank = rank;
                group->medal = medal;
            }
        } else {
            summary.groups.append(
                {label, info.quality == Quality::P2160, medal, 1, rank});
        }
        for (const QJsonValue& subtitle : stream.value(u"subtitles"_s).toArray()) {
            languages.insert(subtitle.toObject().value(u"lang"_s).toString());
        }
    }
    std::stable_sort(summary.groups.begin(), summary.groups.end(),
                     [](const QualityGroup& a, const QualityGroup& b) { return a.rank < b.rank; });
    summary.total = static_cast<int>(streams.size());
    summary.subtitleLanguages = static_cast<int>(languages.size());
    return summary;
}

std::optional<QString> formatReleaseDate(const QString& released) {
    if (released.isEmpty()) {
        return std::nullopt;
    }
    QDateTime date = QDateTime::fromString(released, Qt::ISODateWithMs);
    if (!date.isValid()) {
        date = QDateTime::fromString(released, Qt::ISODate);
    }
    if (!date.isValid()) {
        return std::nullopt;
    }
    date = date.toUTC();
    return u"%1 %2 %3"_s.arg(date.date().day())
        .arg(QLocale::c().monthName(date.date().month(), QLocale::LongFormat))
        .arg(date.date().year());
}

std::optional<qint64> castTmdbId(const QJsonObject& person) {
    for (const QString& key : {u"tmdbId"_s, u"id"_s}) {
        const QJsonValue value = person.value(key);
        if (!value.isDouble()) {
            continue;
        }
        const double number = value.toDouble();
        if (number > 0 && number == std::floor(number) && number <= 9007199254740991.0) {
            return static_cast<qint64>(number);
        }
    }
    return std::nullopt;
}

QList<Credit> creditsOf(const QJsonObject& meta) {
    const QJsonArray pictured = meta.value(u"app_extras"_s).toObject().value(u"cast"_s).toArray();
    QList<Credit> credits;
    if (!pictured.isEmpty()) {
        for (const QJsonValue& value : pictured) {
            const QJsonObject person = value.toObject();
            const QString character = text(person, u"character"_s);
            const QString photo = text(person, u"photo"_s);
            credits.append({text(person, u"name"_s),
                            character.isEmpty() ? std::nullopt : std::optional(character),
                            photo.isEmpty() ? std::nullopt : std::optional(photo),
                            castTmdbId(person)});
        }
    } else {
        for (const QString& name : strings(meta.value(u"cast"_s))) {
            credits.append({name, std::nullopt, std::nullopt, std::nullopt});
        }
    }
    for (const QString& name : strings(meta.value(u"director"_s))) {
        credits.append({name, u"Director"_s, std::nullopt, std::nullopt});
    }
    QSet<QString> seen;
    QList<Credit> unique;
    for (const Credit& credit : credits) {
        const QString key = credit.name.trimmed().toLower();
        if (key.isEmpty() || seen.contains(key)) {
            continue;
        }
        seen.insert(key);
        unique.append(credit);
    }
    return unique;
}

QString personSearchUrl(const QString& name) {
    return u"https://www.imdb.com/find/?q=%1&s=nm"_s.arg(
        QString::fromLatin1(QUrl::toPercentEncoding(name.trimmed())));
}

std::optional<QString> trailerUrl(const QJsonObject& meta) {
    static const QRegularExpression youtubeId(u"^[A-Za-z0-9_-]{6,20}\\z"_s);
    QStringList candidates;
    for (const QJsonValue& trailer : meta.value(u"trailerStreams"_s).toArray()) {
        candidates.append(text(trailer.toObject(), u"ytId"_s));
    }
    for (const QJsonValue& value : meta.value(u"trailers"_s).toArray()) {
        const QJsonObject trailer = value.toObject();
        const QString type = text(trailer, u"type"_s);
        if (type.isEmpty() || type.toLower() == u"trailer"_s) {
            candidates.append(text(trailer, u"source"_s));
        }
    }
    for (const QString& candidate : candidates) {
        if (youtubeId.match(candidate).hasMatch()) {
            return u"https://www.youtube.com/watch?v=%1"_s.arg(candidate);
        }
    }
    return std::nullopt;
}

QList<std::pair<QString, QString>> aboutRows(const QJsonObject& meta) {
    const std::pair<QString, QString> rows[] = {
        {u"Director"_s, strings(meta.value(u"director"_s)).join(u", "_s)},
        {u"Writers"_s, strings(meta.value(u"writer"_s)).join(u", "_s)},
        {u"Released"_s, formatReleaseDate(text(meta, u"released"_s)).value_or(QString())},
        {u"Country"_s, text(meta, u"country"_s)},
        {u"Language"_s, text(meta, u"language"_s)},
        {u"Awards"_s, text(meta, u"awards"_s)},
    };
    QList<std::pair<QString, QString>> kept;
    for (const auto& row : rows) {
        if (!row.second.trimmed().isEmpty()) {
            kept.append(row);
        }
    }
    return kept;
}

QList<EpisodePage> episodePages(const QJsonArray& episodes, int size) {
    QList<EpisodePage> pages;
    for (int start = 0; start < episodes.size(); start += size) {
        QJsonArray chunk;
        for (int index = start;
             index < std::min<int>(start + size, static_cast<int>(episodes.size())); ++index) {
            chunk.append(episodes.at(index));
        }
        const auto numberOf = [](const QJsonValue& video, int fallback) {
            return static_cast<int>(
                json::optionalInteger(video.toObject(), u"episode"_s).value_or(fallback));
        };
        const int first = numberOf(chunk.first(), start + 1);
        const int last = numberOf(chunk.last(), start + static_cast<int>(chunk.size()));
        pages.append(
            {first == last ? u"Episode %1"_s.arg(first) : u"Episodes %1–%2"_s.arg(first).arg(last),
             chunk});
    }
    return pages;
}

int pageContaining(const QList<EpisodePage>& pages, const QString& videoId) {
    if (videoId.isEmpty()) {
        return 0;
    }
    for (int index = 0; index < pages.size(); ++index) {
        for (const QJsonValue& video : pages.at(index).episodes) {
            if (text(video.toObject(), u"id"_s) == videoId) {
                return index;
            }
        }
    }
    return 0;
}

QString movieVideoId(const QJsonObject& meta) {
    const QString hinted =
        text(meta.value(u"behaviorHints"_s).toObject(), u"defaultVideoId"_s).trimmed();
    return hinted.isEmpty() ? text(meta, u"id"_s) : hinted;
}

bool playableFromPreview(const QJsonObject& meta) {
    return text(meta, u"id"_s).startsWith(u"tt"_s) || movieVideoId(meta) != text(meta, u"id"_s);
}

}  // namespace halo::core
