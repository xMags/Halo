#pragma once

#include "search/SearchBoard.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace halo::core {

/// Which people Search shows beside a query's titles, how a person and their
/// credits are described, how a person page lists their work, and how a
/// misspelled name is searched again. The same rules as
/// `packages/core/src/people/rows.ts` and `closest.ts`, held to
/// `packages/core/test/vectors/people.json`.

struct PersonSummary {
    qint64 tmdbId = 0;
    QString name;
    /// `Acting`, `Directing`, `Writing` or another department; empty when unknown.
    QString knownFor;
    std::optional<QString> photo;
    double popularity = 0.0;
    QStringList knownForTitles;
};

struct PersonCredit {
    /// `movie` or `series`.
    QString type;
    QString imdbId;
    qint64 tmdbId = 0;
    QString name;
    std::optional<QString> year;
    std::optional<QString> poster;
    /// `cast`, `director` and `writer`.
    QStringList roles;
    std::optional<QString> character;
    double popularity = 0.0;
};

inline constexpr int kPeopleRowLimit = 3;

/// At most three people whose name holds every word of the query, best named
/// first, then most popular. When a title is named exactly what was typed,
/// only people named exactly that stay. Beside someone with a photo, a
/// namesake without one is nobody the typist meant.
[[nodiscard]] QList<PersonSummary> choosePeopleRow(const QList<PersonSummary>& people,
                                                   const QString& query,
                                                   std::optional<int> bestTitleTier);

/// The best name relevance among `names`, read as the ranking reads it (the
/// full query or its name without a year); nothing for no names.
[[nodiscard]] std::optional<int> bestTitleTier(const QStringList& names, const QString& query,
                                               int currentYear);

/// The one person a name stands for: the exact name, the most popular of
/// several. Nothing when nobody has exactly that name.
[[nodiscard]] std::optional<PersonSummary> exactNamePerson(const QList<PersonSummary>& people,
                                                           const QString& name);

/// A person's films and series as Search titles, in the order given; one
/// without an IMDb id, a name or a searched kind is left out.
[[nodiscard]] QList<SearchTitle> creditTitles(const QList<PersonCredit>& credits);

/// What a person is known for, as a card's line: `Actor`, `Director`,
/// `Writer`, or nothing for another department.
[[nodiscard]] QString knownForLabel(const QString& department);

/// "Director · Dune, Arrival, Sicario", or whichever half is known.
[[nodiscard]] QString personRowLine(const PersonSummary& person);

/// A person page's role chips: every credit, or only those in one role.
enum class FilmographyFilter { All, Acting, Directing, Writing };

[[nodiscard]] bool hasRole(const PersonCredit& credit, FilmographyFilter filter);
/// All, then each role at least one credit has, in chip order.
[[nodiscard]] QList<FilmographyFilter> filmographyFilters(const QList<PersonCredit>& credits);
/// The credits a filter keeps, newest first and those without a year last;
/// within a year, the more popular first.
[[nodiscard]] QList<PersonCredit> filmography(const QList<PersonCredit>& credits,
                                              FilmographyFilter filter);
/// "Actor · Director · Writer", in that order, for the roles held.
[[nodiscard]] QString creditRoleLabel(const QStringList& roles);
/// "2021 · Director · Writer", or the roles alone without a year.
[[nodiscard]] QString creditLine(const PersonCredit& credit);

/// A name as compared: lower case, accents off, anything but letters and
/// digits a space.
[[nodiscard]] QString nameKey(const QString& text);
/// How many letters may differ for a name of this length to still be the one meant.
[[nodiscard]] int allowedDistance(int length);
/// The edit distance between two texts, or `limit + 1` as soon as it is known to be over `limit`.
[[nodiscard]] int editDistance(const QString& a, const QString& b, int limit);
/// The words a misspelled name is searched by: none for a single word, else
/// those of three letters or more, longest first, at most three.
[[nodiscard]] QStringList closestPeopleWords(const QString& query);

}  // namespace halo::core
