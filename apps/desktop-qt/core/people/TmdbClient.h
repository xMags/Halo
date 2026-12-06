#pragma once

#include "async/Reply.h"
#include "net/HttpTransport.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>
#include <optional>

namespace halo::core::people {

/// A small TMDB (themoviedb.org) client for people search, person pages and
/// IMDb/TVDB id lookups, run on this PC with the viewer's own key when Halo
/// is used without an account (the server runs the same client with its own
/// token). Every answer is untrusted third-party JSON: it is read under a
/// size cap and reduced to bounded, checked fields before it is cached or
/// used.
///
/// The credential travels only in the Authorization header (a read token)
/// or, for a 32-hex API key, in the `api_key` query parameter TMDB requires
/// for that kind. It never appears in an error or a log line.
///
/// Answers are cached in memory per client, so a busy search box costs TMDB
/// one request per distinct query an hour.
///
/// The same rules as `packages/core/src/people/tmdb.ts`.

/// The two kinds of TMDB credential: the "API Read Access Token" (a long
/// dotted token, sent as a Bearer header) and the "API Key" (32 hex
/// characters, sent as `api_key`). Both reach the same API.
struct TmdbCredential {
    enum class Kind { ReadToken, ApiKey };
    Kind kind = Kind::ApiKey;
    QString value;

    friend bool operator==(const TmdbCredential&, const TmdbCredential&) = default;
};

/// What was pasted, trimmed, as a credential when it has either shape;
/// nothing otherwise. Only the shape is judged: whether TMDB accepts it is
/// TMDB's to say.
[[nodiscard]] std::optional<TmdbCredential> parseTmdbCredential(const QString& pasted);

struct TmdbPersonSummary {
    qint64 tmdbId = 0;
    QString name;
    /// `Acting`, `Directing`, `Writing`, or empty for none.
    QString knownFor;
    std::optional<QString> photo;
    double popularity = 0.0;
    QStringList knownForTitles;
};

/// One title a person is credited on, roles merged, before its IMDb id is known.
struct CreditCandidate {
    /// `movie` or `series`.
    QString type;
    qint64 tmdbId = 0;
    QString name;
    std::optional<QString> year;
    std::optional<QString> poster;
    /// `cast`, `director`, `writer`, in that order.
    QStringList roles;
    std::optional<QString> character;
    double popularity = 0.0;
};

struct MappedCredit {
    CreditCandidate title;
    QString imdbId;
};

struct TmdbPersonDetails {
    qint64 tmdbId = 0;
    QString name;
    std::optional<QString> photo;
    QString knownFor;
    std::optional<QString> biography;
    /// At most `kMaxPersonCredits`, most popular first.
    QList<CreditCandidate> credits;
};

struct TmdbTitleHit {
    QString type;
    qint64 tmdbId = 0;
    QString name;
    std::optional<QString> year;
    std::optional<QString> poster;
    double popularity = 0.0;
};

struct TmdbPersonHit {
    qint64 tmdbId = 0;
    QString name;
    std::optional<QString> photo;
};

struct TmdbFindResult {
    QList<TmdbTitleHit> movies;
    QList<TmdbTitleHit> series;
    QList<TmdbPersonHit> people;
};

/// The most credits a person page lists, before mapping to IMDb ids.
inline constexpr qsizetype kMaxPersonCredits = 60;
/// IMDb lookups in flight at once while mapping a person's credits.
inline constexpr int kCreditMappingConcurrency = 6;
/// The whole time mapping a person's credits may take.
inline constexpr int kCreditMappingBudgetMilliseconds = 8'000;

/// A person's titles from TMDB's `combined_credits`: cast, directing (crew
/// job "Director") and writing (crew department "Writing"), one entry per
/// title with its roles merged. Films and series only; news, reality and
/// talk shows and appearances as oneself are dropped. Most popular first.
[[nodiscard]] QList<CreditCandidate> selectCredits(const QJsonValue& combinedCredits);

/// A long text cut to at most `max` characters, ending on its last full
/// sentence when one ends in the second half of what fits.
[[nodiscard]] QString endAtSentence(const QString& text, qsizetype max);

class TmdbClient {
public:
    struct Options {
        TmdbCredential credential;
        std::shared_ptr<HttpTransport> transport;
        std::function<qint64()> now;
        /// Told when TMDB refuses the credential (401).
        std::function<void()> onRefused;
    };

    explicit TmdbClient(Options options);

    void searchPeople(const QString& query, Reply<QList<TmdbPersonSummary>> reply) const;
    /// Nothing when TMDB has no person with this id.
    void person(qint64 tmdbId, Reply<std::optional<TmdbPersonDetails>> reply) const;
    /// `kind` is `movie` or `tv`. Nothing when TMDB knows no IMDb id for the
    /// title (that answer is cached too).
    void imdbIdFor(const QString& kind, qint64 tmdbId, Reply<std::optional<QString>> reply) const;
    /// `source` is `tvdb` or `imdb`.
    void find(const QString& source, const QString& id, Reply<TmdbFindResult> reply) const;

    struct State;

private:
    std::shared_ptr<State> state_;
};

/// How a credit is looked up while mapping; `kind` is `movie` or `tv`.
using ImdbLookup =
    std::function<void(const QString& kind, qint64 tmdbId, Reply<std::optional<QString>> reply)>;

struct CreditMapping {
    QList<MappedCredit> credits;
    /// Some credit's id is still unknown: the budget ran out or a lookup failed.
    bool partial = false;
};

/// Gives each credit its IMDb id, keeping the order; one TMDB has no IMDb id
/// for is left out. At most `concurrency` lookups run at once, and no new
/// one starts once `budgetMilliseconds` has passed; a lookup still running
/// then is abandoned. Answers from the event loop.
void mapCreditsToImdb(ImdbLookup lookup, const QList<CreditCandidate>& candidates,
                      std::function<void(CreditMapping)> done,
                      int budgetMilliseconds = kCreditMappingBudgetMilliseconds,
                      int concurrency = kCreditMappingConcurrency);

}  // namespace halo::core::people
