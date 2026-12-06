#include "people/TmdbClient.h"

#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <list>
#include <utility>
#include <vector>

namespace halo::core::people {

namespace {

Q_LOGGING_CATEGORY(lcTmdb, "halo.tmdb")

using Qt::Literals::StringLiterals::operator""_s;

const QString kTmdbBaseUrl = u"https://api.themoviedb.org"_s;
const QString kTmdbImageBase = u"https://image.tmdb.org/t/p"_s;
constexpr int kTmdbTimeoutMilliseconds = 8'000;
constexpr qint64 kMaxTmdbResponseBytes = 2LL * 1024 * 1024;

constexpr qint64 kHour = 3'600'000;
constexpr qint64 kDay = 24 * kHour;

constexpr qsizetype kMaxText = 200;
constexpr qsizetype kMaxBiography = 2'000;
constexpr qsizetype kMaxSearchPeople = 8;
constexpr qsizetype kMaxKnownForTitles = 3;
constexpr double kMaxSafeInteger = 9007199254740991.0;

/// TMDB answered 404; callers see "none" instead.
constexpr int kNotFoundStatus = 404;

Error notFound() {
    return Error{ErrorKind::ServerStatus, u"TMDB has no such entry"_s, kNotFoundStatus};
}

bool isNotFound(const Error& error) {
    return error.kind == ErrorKind::ServerStatus && error.status == kNotFoundStatus;
}

/// JavaScript's `encodeURIComponent`.
QByteArray encodeComponent(const QString& text) {
    return QUrl::toPercentEncoding(text, QByteArrayLiteral("!~*'()"));
}

std::optional<qint64> positiveSafeInteger(const QJsonValue& value) {
    if (!value.isDouble()) {
        return std::nullopt;
    }
    const double number = value.toDouble();
    if (!std::isfinite(number) || std::trunc(number) != number || number <= 0.0 ||
        number > kMaxSafeInteger) {
        return std::nullopt;
    }
    return static_cast<qint64>(number);
}

std::optional<QString> boundedText(const QJsonValue& value) {
    if (!value.isString()) {
        return std::nullopt;
    }
    const QString text = value.toString().trimmed();
    return !text.isEmpty() && text.size() <= kMaxText ? std::optional<QString>(text)
                                                      : std::nullopt;
}

double popularityOf(const QJsonValue& value) {
    const double number = value.isDouble() ? value.toDouble() : 0.0;
    return std::isfinite(number) && number > 0.0 ? number : 0.0;
}

QString departmentOf(const QJsonValue& value) {
    const QString text = value.toString();
    return text == u"Acting"_s || text == u"Directing"_s || text == u"Writing"_s ? text : QString();
}

std::optional<QString> yearOf(const QJsonValue& value) {
    static const QRegularExpression pattern(u"^(\\d{4})-\\d{2}-\\d{2}\\z"_s);
    if (!value.isString()) {
        return std::nullopt;
    }
    const QRegularExpressionMatch match = pattern.match(value.toString());
    return match.hasMatch() ? std::optional<QString>(match.captured(1)) : std::nullopt;
}

std::optional<QString> imageUrl(const QString& size, const QJsonValue& path) {
    static const QRegularExpression pattern(u"^/[A-Za-z0-9_-]{1,100}\\.(?:jpg|jpeg|png|webp)\\z"_s);
    if (!path.isString() || !pattern.match(path.toString()).hasMatch()) {
        return std::nullopt;
    }
    return kTmdbImageBase + u'/' + size + path.toString();
}

std::optional<TmdbTitleHit> titleHit(const QJsonValue& value, const QString& type) {
    if (!value.isObject()) {
        return std::nullopt;
    }
    const QJsonObject entry = value.toObject();
    const bool movie = type == u"movie"_s;
    const std::optional<qint64> tmdbId = positiveSafeInteger(entry.value(u"id"_s));
    const std::optional<QString> name =
        boundedText(entry.value(movie ? u"title"_s : u"name"_s));
    if (!tmdbId || !name) {
        return std::nullopt;
    }
    return TmdbTitleHit{type,
                        *tmdbId,
                        *name,
                        yearOf(entry.value(movie ? u"release_date"_s : u"first_air_date"_s)),
                        imageUrl(u"w342"_s, entry.value(u"poster_path"_s)),
                        popularityOf(entry.value(u"popularity"_s))};
}

/// TMDB TV genres that are not shows a person acted in: News, Reality, Talk.
bool isExcludedTvGenre(const QJsonValue& genre) {
    if (!genre.isDouble()) {
        return false;
    }
    const double id = genre.toDouble();
    return id == 10763 || id == 10764 || id == 10767;
}

std::optional<TmdbTitleHit> creditTitle(const QJsonValue& value) {
    if (!value.isObject()) {
        return std::nullopt;
    }
    const QJsonObject entry = value.toObject();
    const QString mediaType = entry.value(u"media_type"_s).toString();
    if (mediaType == u"tv"_s) {
        for (const QJsonValue& genre : entry.value(u"genre_ids"_s).toArray()) {
            if (isExcludedTvGenre(genre)) {
                return std::nullopt;
            }
        }
        return titleHit(value, u"series"_s);
    }
    if (mediaType == u"movie"_s) {
        return titleHit(value, u"movie"_s);
    }
    return std::nullopt;
}

QList<TmdbPersonSummary> parsePeopleSearch(const QJsonValue& body) {
    QList<TmdbPersonSummary> people;
    for (const QJsonValue& value : body.toObject().value(u"results"_s).toArray()) {
        if (people.size() >= kMaxSearchPeople) {
            break;
        }
        if (!value.isObject()) {
            continue;
        }
        const QJsonObject entry = value.toObject();
        const std::optional<qint64> tmdbId = positiveSafeInteger(entry.value(u"id"_s));
        const std::optional<QString> name = boundedText(entry.value(u"name"_s));
        if (!tmdbId || !name) {
            continue;
        }
        QStringList titles;
        for (const QJsonValue& title : entry.value(u"known_for"_s).toArray()) {
            if (titles.size() >= kMaxKnownForTitles) {
                break;
            }
            if (!title.isObject()) {
                continue;
            }
            std::optional<QString> text = boundedText(title.toObject().value(u"title"_s));
            if (!text) {
                text = boundedText(title.toObject().value(u"name"_s));
            }
            if (text) {
                titles.append(*text);
            }
        }
        people.append(TmdbPersonSummary{*tmdbId, *name, departmentOf(entry.value(u"known_for_department"_s)),
                                        imageUrl(u"w185"_s, entry.value(u"profile_path"_s)),
                                        popularityOf(entry.value(u"popularity"_s)), titles});
    }
    return people;
}

std::optional<TmdbPersonDetails> parsePersonDetails(const QJsonValue& value) {
    if (!value.isObject()) {
        return std::nullopt;
    }
    const QJsonObject body = value.toObject();
    const std::optional<qint64> tmdbId = positiveSafeInteger(body.value(u"id"_s));
    const std::optional<QString> name = boundedText(body.value(u"name"_s));
    if (!tmdbId || !name) {
        return std::nullopt;
    }
    const QJsonValue biography = body.value(u"biography"_s);
    const QString text =
        biography.isString() ? endAtSentence(biography.toString().trimmed(), kMaxBiography) : QString();
    return TmdbPersonDetails{*tmdbId,
                             *name,
                             imageUrl(u"w185"_s, body.value(u"profile_path"_s)),
                             departmentOf(body.value(u"known_for_department"_s)),
                             text.isEmpty() ? std::nullopt : std::optional<QString>(text),
                             selectCredits(body.value(u"combined_credits"_s))};
}

TmdbFindResult parseFind(const QJsonValue& value) {
    TmdbFindResult result;
    const QJsonObject body = value.toObject();
    for (const QJsonValue& entry : body.value(u"movie_results"_s).toArray()) {
        if (auto hit = titleHit(entry, u"movie"_s)) {
            result.movies.append(*hit);
        }
    }
    for (const QJsonValue& entry : body.value(u"tv_results"_s).toArray()) {
        if (auto hit = titleHit(entry, u"series"_s)) {
            result.series.append(*hit);
        }
    }
    for (const QJsonValue& entry : body.value(u"person_results"_s).toArray()) {
        const QJsonObject person = entry.toObject();
        const std::optional<qint64> tmdbId = positiveSafeInteger(person.value(u"id"_s));
        const std::optional<QString> name = boundedText(person.value(u"name"_s));
        if (entry.isObject() && tmdbId && name) {
            result.people.append(
                TmdbPersonHit{*tmdbId, *name, imageUrl(u"w185"_s, person.value(u"profile_path"_s))});
        }
    }
    return result;
}

/// An in-memory cache with a time to live and a size cap. Expiry is checked
/// on read; over the cap the least recently used entry goes first. Loads of
/// the same key share one request, and a failed load is not cached.
template <typename V>
class TtlCache {
public:
    TtlCache(qsizetype maxEntries, qint64 ttlMilliseconds)
        : maxEntries_(maxEntries), ttl_(ttlMilliseconds) {}

    using Loader = std::function<void(Reply<V> loaded)>;

    void getOrLoad(const QString& key, qint64 now, const std::function<qint64()>& clock,
                   const Loader& loader, Reply<V> reply) {
        if (const std::optional<V> hit = lookup(key, now)) {
            QTimer::singleShot(0, [reply = std::move(reply), value = *hit] { reply(value); });
            return;
        }
        auto waiting = loading_.find(key);
        if (waiting != loading_.end()) {
            waiting->push_back(std::move(reply));
            return;
        }
        loading_.insert(key, {std::move(reply)});
        const quint64 generation = generation_;
        loader([this, key, generation, clock](Result<V> loaded) {
            if (loaded && generation == generation_) {
                set(key, *loaded, clock());
            }
            std::vector<Reply<V>> waiters = loading_.take(key);
            for (const Reply<V>& waiter : waiters) {
                waiter(loaded);
            }
        });
    }

private:
    struct Entry {
        V value;
        qint64 expiresAt = 0;
        typename std::list<QString>::iterator place;
    };

    std::optional<V> lookup(const QString& key, qint64 now) {
        auto found = entries_.find(key);
        if (found == entries_.end()) {
            return std::nullopt;
        }
        if (now >= found->expiresAt) {
            order_.erase(found->place);
            entries_.erase(found);
            return std::nullopt;
        }
        // Most recently used goes to the back.
        order_.splice(order_.end(), order_, found->place);
        return found->value;
    }

    void set(const QString& key, const V& value, qint64 now) {
        auto found = entries_.find(key);
        if (found != entries_.end()) {
            order_.erase(found->place);
            entries_.erase(found);
        }
        order_.push_back(key);
        entries_.insert(key, Entry{value, now + ttl_, std::prev(order_.end())});
        while (entries_.size() > maxEntries_ && !order_.empty()) {
            entries_.remove(order_.front());
            order_.pop_front();
        }
    }

    qsizetype maxEntries_;
    qint64 ttl_;
    QHash<QString, Entry> entries_;
    std::list<QString> order_;
    QHash<QString, std::vector<Reply<V>>> loading_;
    quint64 generation_ = 0;
};

}  // namespace

struct TmdbClient::State {
    TmdbCredential credential;
    std::shared_ptr<HttpTransport> transport;
    std::function<qint64()> now;
    std::function<void()> onRefused;

    TtlCache<QList<TmdbPersonSummary>> searchPeople{1'000, kHour};
    TtlCache<std::optional<TmdbPersonDetails>> person{500, 6 * kHour};
    TtlCache<std::optional<QString>> imdbId{20'000, 7 * kDay};
    TtlCache<TmdbFindResult> find{5'000, 7 * kDay};

    /// GETs `pathAndQuery` from TMDB and reads its JSON. A 404 is
    /// `notFound()`; any other failing status is a `ServerStatus` carrying
    /// it; the message never holds the URL, which may hold the key.
    void getJson(const QString& pathAndQuery, Reply<QJsonValue> reply) const {
        QByteArray target = (kTmdbBaseUrl + pathAndQuery).toUtf8();
        HttpRequest request;
        request.method = QByteArrayLiteral("GET");
        request.headers.append({QByteArrayLiteral("Accept"), QByteArrayLiteral("application/json")});
        if (credential.kind == TmdbCredential::Kind::ReadToken) {
            request.headers.append(
                {QByteArrayLiteral("Authorization"), "Bearer " + credential.value.toUtf8()});
        } else {
            target += (pathAndQuery.contains(u'?') ? '&' : '?') + QByteArrayLiteral("api_key=") +
                      encodeComponent(credential.value);
        }
        request.url = QUrl::fromEncoded(target);
        request.timeoutMilliseconds = kTmdbTimeoutMilliseconds;
        request.maxBodyBytes = kMaxTmdbResponseBytes;
        const std::function<void()> refused = onRefused;
        static_cast<void>(transport->send(
            std::move(request),
            [refused, reply = std::move(reply)](Result<HttpResponse> answer) {
                if (!answer) {
                    reply(std::unexpected(Error{answer.error().kind, u"TMDB request failed"_s}));
                    return;
                }
                if (answer->status == kNotFoundStatus) {
                    reply(std::unexpected(notFound()));
                    return;
                }
                if (answer->status < 200 || answer->status >= 300) {
                    if (answer->status == 401 && refused) {
                        refused();
                    }
                    reply(std::unexpected(Error{ErrorKind::ServerStatus,
                                                u"TMDB request failed with %1"_s.arg(answer->status),
                                                answer->status}));
                    return;
                }
                QByteArray body = answer->body;
                if (body.startsWith("\xEF\xBB\xBF")) {
                    body.remove(0, 3);
                }
                QJsonParseError error{};
                const QJsonDocument document = QJsonDocument::fromJson(body, &error);
                if (error.error != QJsonParseError::NoError) {
                    reply(std::unexpected(Error{ErrorKind::InvalidResponse, u"TMDB answer is not JSON"_s}));
                    return;
                }
                reply(document.isArray() ? QJsonValue(document.array())
                                         : QJsonValue(document.object()));
            }));
    }
};

std::optional<TmdbCredential> parseTmdbCredential(const QString& pasted) {
    static const QRegularExpression edges(u"^[ \\t\\r\\n]+|[ \\t\\r\\n]+$"_s);
    static const QRegularExpression apiKey(u"^[0-9a-fA-F]{32}\\z"_s);
    static const QRegularExpression token(u"^[A-Za-z0-9_-]+\\.[A-Za-z0-9_-]+\\.[A-Za-z0-9_-]+\\z"_s);
    QString value = pasted;
    value.replace(edges, QString());
    if (apiKey.match(value).hasMatch()) {
        return TmdbCredential{TmdbCredential::Kind::ApiKey, value};
    }
    if (value.size() < 100 || value.size() > 2048) {
        return std::nullopt;
    }
    if (!token.match(value).hasMatch()) {
        return std::nullopt;
    }
    return TmdbCredential{TmdbCredential::Kind::ReadToken, value};
}

QList<CreditCandidate> selectCredits(const QJsonValue& combinedCredits) {
    if (!combinedCredits.isObject()) {
        return {};
    }
    static const QRegularExpression self(u"^(?:self|himself|herself)(?:\\s*[-(:].*)?\\z"_s,
                                         QRegularExpression::CaseInsensitiveOption);
    QList<CreditCandidate> byTitle;
    QHash<QString, qsizetype> at;
    const auto add = [&](const QJsonValue& entry, const QString& role) {
        const std::optional<TmdbTitleHit> hit = creditTitle(entry);
        if (!hit) {
            return;
        }
        const std::optional<QString> character =
            role == u"cast"_s ? boundedText(entry.toObject().value(u"character"_s)) : std::nullopt;
        if (character && self.match(*character).hasMatch()) {
            return;
        }
        const QString key = hit->type + u':' + QString::number(hit->tmdbId);
        const auto found = at.constFind(key);
        if (found == at.constEnd()) {
            at.insert(key, byTitle.size());
            byTitle.append(CreditCandidate{hit->type, hit->tmdbId, hit->name, hit->year, hit->poster,
                                           {role}, character, hit->popularity});
            return;
        }
        CreditCandidate& existing = byTitle[*found];
        if (!existing.roles.contains(role)) {
            existing.roles.append(role);
        }
        if (!existing.character) {
            existing.character = character;
        }
        existing.popularity = std::max(existing.popularity, hit->popularity);
    };
    const QJsonObject credits = combinedCredits.toObject();
    for (const QJsonValue& entry : credits.value(u"cast"_s).toArray()) {
        add(entry, u"cast"_s);
    }
    for (const QJsonValue& entry : credits.value(u"crew"_s).toArray()) {
        if (!entry.isObject()) {
            continue;
        }
        const QJsonObject crew = entry.toObject();
        if (crew.value(u"job"_s).toString() == u"Director"_s) {
            add(entry, u"director"_s);
        }
        if (crew.value(u"department"_s).toString() == u"Writing"_s) {
            add(entry, u"writer"_s);
        }
    }
    const QStringList roleOrder{u"cast"_s, u"director"_s, u"writer"_s};
    for (CreditCandidate& credit : byTitle) {
        std::stable_sort(credit.roles.begin(), credit.roles.end(),
                         [&roleOrder](const QString& a, const QString& b) {
                             return roleOrder.indexOf(a) < roleOrder.indexOf(b);
                         });
    }
    std::stable_sort(byTitle.begin(), byTitle.end(),
                     [](const CreditCandidate& a, const CreditCandidate& b) {
                         if (a.popularity != b.popularity) {
                             return a.popularity > b.popularity;
                         }
                         return a.tmdbId < b.tmdbId;
                     });
    if (byTitle.size() > kMaxPersonCredits) {
        byTitle.resize(kMaxPersonCredits);
    }
    return byTitle;
}

QString endAtSentence(const QString& text, qsizetype max) {
    if (text.size() <= max) {
        return text;
    }
    static const QRegularExpression sentenceEnd(u"[.!?][\"')\\]]?(?=\\s)"_s);
    const QString cut = text.first(max);
    qsizetype end = -1;
    QRegularExpressionMatchIterator matches = sentenceEnd.globalMatch(cut);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        end = match.capturedEnd();
    }
    // Compared as JavaScript does: `end >= max / 2` in real numbers.
    return end >= 0 && 2 * end >= max ? cut.first(end) : cut;
}

TmdbClient::TmdbClient(Options options) : state_(std::make_shared<State>()) {
    state_->credential = std::move(options.credential);
    state_->transport = std::move(options.transport);
    state_->now = options.now ? std::move(options.now)
                              : std::function<qint64()>([] { return QDateTime::currentMSecsSinceEpoch(); });
    state_->onRefused = std::move(options.onRefused);
}

void TmdbClient::searchPeople(const QString& query, Reply<QList<TmdbPersonSummary>> reply) const {
    const QString q = query.trimmed();
    const std::shared_ptr<State> state = state_;
    state->searchPeople.getOrLoad(
        q.toLower(), state->now(), state->now,
        [state, q](Reply<QList<TmdbPersonSummary>> loaded) {
            state->getJson(u"/3/search/person?query="_s + QString::fromLatin1(encodeComponent(q)) +
                               u"&include_adult=false"_s,
                           [state, loaded](Result<QJsonValue> body) {
                               // Holds the caches until the answer is in.
                               static_cast<void>(state);
                               if (!body) {
                                   loaded(std::unexpected(body.error()));
                                   return;
                               }
                               loaded(parsePeopleSearch(*body));
                           });
        },
        std::move(reply));
}

void TmdbClient::person(qint64 tmdbId, Reply<std::optional<TmdbPersonDetails>> reply) const {
    if (tmdbId <= 0) {
        QTimer::singleShot(0, [reply = std::move(reply)] {
            reply(std::unexpected(Error{ErrorKind::InvalidResponse, u"TMDB ids are positive whole numbers"_s}));
        });
        return;
    }
    const std::shared_ptr<State> state = state_;
    // A person TMDB does not know is not cached, as the server's client
    // keeps only people it found.
    state->person.getOrLoad(
        QString::number(tmdbId), state->now(), state->now,
        [state, tmdbId](Reply<std::optional<TmdbPersonDetails>> loaded) {
            state->getJson(
                u"/3/person/%1?append_to_response=combined_credits,external_ids"_s.arg(tmdbId),
                [state, loaded](Result<QJsonValue> body) {
                    // Holds the caches until the answer is in.
                    static_cast<void>(state);
                    if (!body) {
                        loaded(std::unexpected(body.error()));
                        return;
                    }
                    std::optional<TmdbPersonDetails> details = parsePersonDetails(*body);
                    // An answer without a usable name is no such person.
                    if (!details) {
                        loaded(std::unexpected(notFound()));
                        return;
                    }
                    loaded(std::move(details));
                });
        },
        [reply = std::move(reply)](Result<std::optional<TmdbPersonDetails>> details) {
            if (!details && isNotFound(details.error())) {
                reply(std::optional<TmdbPersonDetails>());
                return;
            }
            reply(std::move(details));
        });
}

void TmdbClient::imdbIdFor(const QString& kind, qint64 tmdbId,
                           Reply<std::optional<QString>> reply) const {
    const std::shared_ptr<State> state = state_;
    state->imdbId.getOrLoad(
        kind + u':' + QString::number(tmdbId), state->now(), state->now,
        [state, kind, tmdbId](Reply<std::optional<QString>> loaded) {
            state->getJson(u"/3/%1/%2/external_ids"_s.arg(kind).arg(tmdbId),
                           [state, loaded](Result<QJsonValue> body) {
                               // Holds the caches until the answer is in.
                               static_cast<void>(state);
                               static const QRegularExpression imdbTitle(u"^tt\\d{1,10}\\z"_s);
                               if (!body) {
                                   // TMDB no longer knowing the title is an answer.
                                   if (isNotFound(body.error())) {
                                       loaded(std::optional<QString>());
                                       return;
                                   }
                                   loaded(std::unexpected(body.error()));
                                   return;
                               }
                               const QJsonValue id = body->toObject().value(u"imdb_id"_s);
                               loaded(id.isString() && imdbTitle.match(id.toString()).hasMatch()
                                          ? std::optional<QString>(id.toString())
                                          : std::nullopt);
                           });
        },
        std::move(reply));
}

void TmdbClient::find(const QString& source, const QString& id, Reply<TmdbFindResult> reply) const {
    static const QRegularExpression plain(u"^[A-Za-z0-9]{1,32}\\z"_s);
    if (!plain.match(id).hasMatch()) {
        QTimer::singleShot(0, [reply = std::move(reply)] {
            reply(std::unexpected(Error{ErrorKind::InvalidResponse, u"find id must be 1 to 32 letters or digits"_s}));
        });
        return;
    }
    const QString externalSource = source == u"tvdb"_s ? u"tvdb_id"_s : u"imdb_id"_s;
    const std::shared_ptr<State> state = state_;
    state->find.getOrLoad(
        source + u':' + id, state->now(), state->now,
        [state, id, externalSource](Reply<TmdbFindResult> loaded) {
            state->getJson(u"/3/find/"_s + QString::fromLatin1(encodeComponent(id)) +
                               u"?external_source="_s + externalSource,
                           [state, loaded](Result<QJsonValue> body) {
                               // Holds the caches until the answer is in.
                               static_cast<void>(state);
                               if (!body) {
                                   if (isNotFound(body.error())) {
                                       loaded(TmdbFindResult{});
                                       return;
                                   }
                                   loaded(std::unexpected(body.error()));
                                   return;
                               }
                               loaded(parseFind(*body));
                           });
        },
        std::move(reply));
}

void mapCreditsToImdb(ImdbLookup lookup, const QList<CreditCandidate>& candidates,
                      std::function<void(CreditMapping)> done, int budgetMilliseconds,
                      int concurrency) {
    struct Run {
        QList<CreditCandidate> candidates;
        std::vector<std::optional<std::optional<QString>>> ids;
        qsizetype next = 0;
        int working = 0;
        bool partial = false;
        bool finished = false;
        qint64 deadline = 0;
        ImdbLookup lookup;
        std::function<void(CreditMapping)> done;
        std::function<void()> work;
    };
    auto run = std::make_shared<Run>();
    run->candidates = candidates;
    run->ids.resize(static_cast<std::size_t>(candidates.size()));
    run->deadline = QDateTime::currentMSecsSinceEpoch() + budgetMilliseconds;
    run->lookup = std::move(lookup);
    run->done = std::move(done);

    const auto finish = [](const std::shared_ptr<Run>& r) {
        if (std::exchange(r->finished, true)) {
            return;
        }
        CreditMapping mapping;
        mapping.partial = r->partial;
        for (qsizetype i = 0; i < r->candidates.size(); ++i) {
            const auto& id = r->ids[static_cast<std::size_t>(i)];
            if (id.has_value() && id->has_value()) {
                mapping.credits.append(MappedCredit{r->candidates.at(i), **id});
            }
        }
        auto deliver = std::move(r->done);
        deliver(std::move(mapping));
    };

    // One worker's next lookup; it ends when the list or the time runs out.
    std::weak_ptr<Run> weak = run;
    run->work = [weak, finish] {
        const std::shared_ptr<Run> r = weak.lock();
        if (r == nullptr || r->finished) {
            return;
        }
        if (r->next >= r->candidates.size() ||
            QDateTime::currentMSecsSinceEpoch() >= r->deadline) {
            if (r->next < r->candidates.size()) {
                r->partial = true;
            }
            if (--r->working == 0) {
                finish(r);
            }
            return;
        }
        const qsizetype index = r->next++;
        const CreditCandidate& credit = r->candidates.at(index);
        r->lookup(credit.type == u"movie"_s ? u"movie"_s : u"tv"_s, credit.tmdbId,
                  [r, index](Result<std::optional<QString>> id) {
                      if (r->finished) {
                          return;
                      }
                      if (id) {
                          r->ids[static_cast<std::size_t>(index)] = std::move(*id);
                      } else {
                          r->partial = true;
                      }
                      if (r->work) {
                          r->work();
                      }
                  });
    };

    const int workers = static_cast<int>(
        std::min<qsizetype>(std::max(1, concurrency), candidates.size()));
    if (workers == 0) {
        QTimer::singleShot(0, [run, finish] { finish(run); });
        return;
    }
    run->working = workers;
    // Real time, so a hung lookup cannot hold the page past the budget.
    QTimer::singleShot(std::max(0, budgetMilliseconds), [run, finish] {
        if (!run->finished) {
            run->partial = true;
            finish(run);
        }
    });
    for (int i = 0; i < workers; ++i) {
        QTimer::singleShot(0, [run] {
            if (run->work) {
                run->work();
            }
        });
    }
}

}  // namespace halo::core::people
