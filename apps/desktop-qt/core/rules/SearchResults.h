#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <optional>

namespace halo::core {

/// The search rules every client shares about one title: how well its name
/// answers a query, the identities two add-ons' copies of it share, how
/// those copies become one, and whether its poster is a poster at all. The
/// ranking and the board built on them are in `SearchBoard`. A title is a
/// JSON object as an add-on sent it (`id`, `type`, `name`, `poster`,
/// `releaseInfo`, `imdbRating`, `description`, ...); fields these rules do
/// not know are kept as they came.
///
/// The same rules as `packages/core/src/search/results.ts`, held to
/// `packages/core/test/vectors/search-results.json`.

/// A catalog's titles without repeats (by `type:id`); add-ons sometimes
/// list one title twice.
[[nodiscard]] QJsonArray uniqueMetas(const QJsonArray& metas);

/// `type:id`, the identity two add-ons share for one title.
[[nodiscard]] QString metaKey(const QJsonObject& meta);

/// Lower case without accents, so "Amélie" is found by "amelie".
[[nodiscard]] QString foldedText(const QString& text);

/// How well a title's name answers the query, lower is better: the name is
/// the query (0), starts with its words (1), starts with it mid-word, as
/// "Doctor Stranger" does for "doctor strange" and any title does while its
/// name is still being typed (2), holds every word of it (3), holds every
/// word inside longer words (4), holds some of them (5), or none (6).
/// Add-ons answer from descriptions and alternative titles too, which is how
/// a search for one film returns titles that share no word with it; those
/// belong last, not among the first results.
[[nodiscard]] int nameRelevance(const QString& name, const QString& query);

/// The same titles, best-named for the query first. Within one level of
/// relevance the order given stays, which is the add-ons' own ranking.
[[nodiscard]] QJsonArray byRelevance(const QJsonArray& metas, const QString& query);

/// Whether an id is an IMDb title id, `tt` and digits.
[[nodiscard]] bool isImdbId(const QString& id);

/// Whether a name opens with a studio's product code, `ABCD-123 ...`: how
/// adult video is catalogued. A general search is never for one of these, and
/// its poster is nothing to put on a screen unasked.
[[nodiscard]] bool isProductCodeName(const QString& name);

/// The first four-digit year of a release line: `2021`, `2016–2025` and
/// `2024-` all give their start.
[[nodiscard]] std::optional<QString> releaseYear(const std::optional<QString>& releaseInfo);

/// Every identity a title can be recognised by. Add-ons name the same title
/// by different ids (Cinemeta's IMDb `tt...`, TMDB's own numbers), so besides
/// its id a title is known by its IMDb id, and by its kind, name and year
/// together: "Dune" from 2021 is one film whichever add-on lists it. Without
/// a year a name alone is not trusted, since remakes share names.
[[nodiscard]] QStringList titleIdentities(const QJsonObject& meta);

/// A title whose name carries its year, as "Doctor Strange (2016)" does on
/// entries an add-on made from file names: the name without it, and the year
/// as the release line when there was none.
[[nodiscard]] QJsonObject withYearOutOfName(QJsonObject meta);

/// Whether an add-on's answer already says the title has no poster: none
/// sent, a link built from a missing image, or a card the add-on draws in
/// its place. An entry made from a file name is known by its id as well.
[[nodiscard]] bool hasNoPoster(const QJsonObject& meta);

/// Two copies of one title as one. The better-ranked copy leads, unless only
/// the other is named by its IMDb id: that is the id every add-on can find
/// streams and details by, where an add-on's own id works with that add-on
/// alone.
[[nodiscard]] QJsonObject mergeCopies(const QJsonObject& kept, const QJsonObject& other);

/// The better-ranked copy of a title, with what only the other copy knew.
/// Cinemeta ranks well but sends a name, a year and a poster link that is
/// often dead; the TMDB add-on sends a rating and a poster that loads. The id
/// stays the kept copy's, since that is the one streams are found by.
[[nodiscard]] QJsonObject fillMissingDetails(QJsonObject kept, const QJsonObject& other);

}  // namespace halo::core
