#include "people/PeopleAnswers.h"

#include "people/ClosestPeople.h"

#include <QJsonArray>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QTimer>

#include <cmath>
#include <utility>

namespace halo::core::people {

namespace {

Q_LOGGING_CATEGORY(lcPeople, "halo.people")

using Qt::Literals::StringLiterals::operator""_s;

constexpr qsizetype kQueryMin = 2;
constexpr qsizetype kQueryMax = 120;

QJsonValue orNull(const std::optional<QString>& text) {
    return text.has_value() ? QJsonValue(*text) : QJsonValue(QJsonValue::Null);
}

QJsonValue orNullIfEmpty(const QString& text) {
    return text.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(text);
}

QJsonObject personJson(const TmdbPersonSummary& person) {
    return QJsonObject{{u"tmdbId"_s, static_cast<double>(person.tmdbId)},
                       {u"name"_s, person.name},
                       {u"knownFor"_s, orNullIfEmpty(person.knownFor)},
                       {u"photo"_s, orNull(person.photo)},
                       {u"popularity"_s, person.popularity},
                       {u"knownForTitles"_s, QJsonArray::fromStringList(person.knownForTitles)}};
}

QJsonArray peopleJson(const QList<TmdbPersonSummary>& people) {
    QJsonArray list;
    for (const TmdbPersonSummary& person : people) {
        list.append(personJson(person));
    }
    return list;
}

RouteAnswer error(int status, const QString& message) {
    return RouteAnswer{status, QJsonObject{{u"error"_s, message}}};
}

/// Answered from the event loop, as every answer is.
void answerLater(const AnswerReply& reply, RouteAnswer answer) {
    QTimer::singleShot(0, [reply, answer = std::move(answer)] { reply(answer); });
}

/// Says what failed upstream without naming a URL or a credential.
void logFailure(const char* where, const Error& failure) {
    qCInfo(lcPeople) << where << "failed:" << errorKindName(failure.kind) << failure.status;
}

}  // namespace

void peopleSearchAnswer(const TmdbClient& client, const QString& rawQuery, AnswerReply reply) {
    const QString q = rawQuery.trimmed();
    if (q.size() < kQueryMin || q.size() > kQueryMax) {
        answerLater(reply, error(400, u"q must be 2 to 120 characters"_s));
        return;
    }
    client.searchPeople(q, [client, q, reply](Result<QList<TmdbPersonSummary>> people) {
        if (!people) {
            logFailure("people search", people.error());
            reply(error(502, u"lookup failed"_s));
            return;
        }
        if (!people->isEmpty()) {
            reply(RouteAnswer{200, QJsonObject{{u"people"_s, peopleJson(*people)}}});
            return;
        }
        // Nobody by that spelling. A failure here is still "nobody".
        closestPeople(
            [client](const QString& word, Reply<QList<TmdbPersonSummary>> answer) {
                client.searchPeople(word, std::move(answer));
            },
            q, [reply](Result<std::optional<ClosestPeople>> closest) {
                if (!closest) {
                    logFailure("closest people", closest.error());
                }
                if (!closest || !closest->has_value()) {
                    reply(RouteAnswer{200, QJsonObject{{u"people"_s, QJsonArray()}}});
                    return;
                }
                reply(RouteAnswer{200, QJsonObject{{u"people"_s, peopleJson((*closest)->people)},
                                                   {u"corrected"_s, (*closest)->corrected}}});
            });
    });
}

void personAnswer(const TmdbClient& client, const QString& rawId, AnswerReply reply) {
    static const QRegularExpression digits(u"^\\d{1,16}\\z"_s);
    // Up to 16 digits fit a double; beyond 2^53 is not a safe integer.
    const double number = digits.match(rawId).hasMatch() ? rawId.toDouble() : std::nan("");
    if (!std::isfinite(number) || number <= 0 || number > 9007199254740991.0) {
        answerLater(reply, error(400, u"tmdbId must be a positive whole number"_s));
        return;
    }
    const auto tmdbId = static_cast<qint64>(number);
    client.person(tmdbId, [client, reply](Result<std::optional<TmdbPersonDetails>> details) {
        if (!details) {
            logFailure("person", details.error());
            reply(error(502, u"lookup failed"_s));
            return;
        }
        if (!details->has_value()) {
            reply(error(404, u"person not found"_s));
            return;
        }
        const TmdbPersonDetails person = **details;
        mapCreditsToImdb(
            [client](const QString& kind, qint64 id, Reply<std::optional<QString>> answer) {
                client.imdbIdFor(kind, id, std::move(answer));
            },
            person.credits, [person, reply](CreditMapping mapping) {
                QJsonArray credits;
                for (const MappedCredit& credit : mapping.credits) {
                    const CreditCandidate& t = credit.title;
                    credits.append(QJsonObject{{u"type"_s, t.type},
                                               {u"imdbId"_s, credit.imdbId},
                                               {u"tmdbId"_s, static_cast<double>(t.tmdbId)},
                                               {u"name"_s, t.name},
                                               {u"year"_s, orNull(t.year)},
                                               {u"poster"_s, orNull(t.poster)},
                                               {u"roles"_s, QJsonArray::fromStringList(t.roles)},
                                               {u"character"_s, orNull(t.character)},
                                               {u"popularity"_s, t.popularity}});
                }
                reply(RouteAnswer{
                    200, QJsonObject{{u"person"_s,
                                      QJsonObject{{u"tmdbId"_s, static_cast<double>(person.tmdbId)},
                                                  {u"name"_s, person.name},
                                                  {u"photo"_s, orNull(person.photo)},
                                                  {u"knownFor"_s, orNullIfEmpty(person.knownFor)},
                                                  {u"biography"_s, orNull(person.biography)}}},
                                     {u"credits"_s, credits},
                                     {u"partial"_s, mapping.partial}}});
            });
    });
}

void lookupAnswer(const TmdbClient& client, const QString& source, const QString& rawId,
                  AnswerReply reply) {
    static const QRegularExpression tvdbId(u"^\\d{1,10}\\z"_s);
    static const QRegularExpression imdbId(u"^(?:tt|nm)\\d{1,10}\\z"_s);
    if (source != u"tvdb"_s && source != u"imdb"_s) {
        answerLater(reply, error(400, u"source must be tvdb or imdb"_s));
        return;
    }
    if (source == u"tvdb"_s && !tvdbId.match(rawId).hasMatch()) {
        answerLater(reply, error(400, u"a tvdb id is digits only"_s));
        return;
    }
    if (source == u"imdb"_s && !imdbId.match(rawId).hasMatch()) {
        answerLater(reply, error(400, u"an imdb id is tt or nm followed by digits"_s));
        return;
    }
    client.find(source, rawId, [client, source, rawId, reply](Result<TmdbFindResult> found) {
        if (!found) {
            logFailure("id lookup", found.error());
            reply(error(502, u"lookup failed"_s));
            return;
        }
        if (source == u"imdb"_s && rawId.startsWith(u"nm"_s)) {
            if (found->people.isEmpty()) {
                reply(error(404, u"not found"_s));
                return;
            }
            const TmdbPersonHit& person = found->people.first();
            reply(RouteAnswer{200, QJsonObject{{u"kind"_s, u"person"_s},
                                               {u"tmdbId"_s, static_cast<double>(person.tmdbId)},
                                               {u"name"_s, person.name},
                                               {u"photo"_s, orNull(person.photo)}}});
            return;
        }
        // TVDB numbers series first; an IMDb title id names one or the other.
        const QList<TmdbTitleHit>& first = source == u"tvdb"_s ? found->series : found->movies;
        const QList<TmdbTitleHit>& second = source == u"tvdb"_s ? found->movies : found->series;
        if (first.isEmpty() && second.isEmpty()) {
            reply(error(404, u"not found"_s));
            return;
        }
        const TmdbTitleHit title = first.isEmpty() ? second.first() : first.first();
        const auto answer = [title, reply](const std::optional<QString>& imdb) {
            if (!imdb.has_value()) {
                reply(error(404, u"not found"_s));
                return;
            }
            reply(RouteAnswer{200, QJsonObject{{u"kind"_s, u"title"_s},
                                               {u"type"_s, title.type},
                                               {u"id"_s, *imdb},
                                               {u"name"_s, title.name},
                                               {u"year"_s, orNull(title.year)},
                                               {u"poster"_s, orNull(title.poster)}}});
        };
        if (source == u"imdb"_s) {
            answer(rawId);
            return;
        }
        client.imdbIdFor(title.type == u"movie"_s ? u"movie"_s : u"tv"_s, title.tmdbId,
                         [answer, reply](Result<std::optional<QString>> imdb) {
                             if (!imdb) {
                                 logFailure("id lookup", imdb.error());
                                 reply(error(502, u"lookup failed"_s));
                                 return;
                             }
                             answer(*imdb);
                         });
    });
}

}  // namespace halo::core::people
