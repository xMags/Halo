#pragma once

#include "people/PeopleRows.h"

#include <QJsonObject>
#include <QList>
#include <QString>

#include <optional>

namespace halo::core {

/// The people and credits a Halo server answers, read on the client. The same
/// rules as `packages/core/src/people/readers.ts`. Everything here is
/// untrusted: text is bounded and stripped of control characters, pictures
/// are taken only from TMDB's own image host over https, ids only in their
/// exact shapes, and a bad entry is skipped rather than failing the answer.

/// At most this many people from one search, titles a person is known for,
/// and credits on a person page.
inline constexpr int kMaximumPeople = 8;
inline constexpr int kMaximumKnownForTitles = 3;
inline constexpr int kMaximumCredits = 60;

/// `GET /people/search`.
struct PeopleSearch {
    /// Each person once, in the server's order.
    QList<PersonSummary> people;
    /// The name a misspelling was read as, when it names one of `people`.
    std::optional<QString> corrected;
};

/// `GET /people/:tmdbId`.
struct PersonDetail {
    qint64 tmdbId = 0;
    QString name;
    std::optional<QString> photo;
    /// `Acting`, `Directing` or `Writing`; empty for anything else.
    QString knownFor;
    /// Line breaks kept, at most 2000 characters.
    std::optional<QString> biography;
    /// Each title once; only credits that can be opened and that hold a role.
    QList<PersonCredit> credits;
    /// Some credits could not be given an IMDb id in time.
    bool partial = false;
};

/// Whether `url` is a picture on TMDB's own image host over https, with a
/// plain path.
[[nodiscard]] bool isTmdbImageUrl(const QString& url);

[[nodiscard]] PeopleSearch readPeopleSearch(const QJsonObject& answer);

/// Nothing when the answer names nobody.
[[nodiscard]] std::optional<PersonDetail> readPerson(const QJsonObject& answer);

}  // namespace halo::core
