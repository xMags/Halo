#pragma once

#include "async/Reply.h"
#include "people/TmdbClient.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

namespace halo::core::people {

/// A misspelled name: TMDB's people search forgives no typo, so a name it
/// finds nobody for is searched again one word at a time, and only the
/// people whose whole name is nearly what was typed are kept. At least one
/// word has to be spelled right (or begin the real word) for the person to
/// turn up at all.
///
/// The same rules as `packages/core/src/people/closest.ts`; the name
/// comparisons are `PeopleRows`' own, held to the shared cases in
/// `packages/core/test/vectors/people.json`.

struct ClosestPeople {
    /// Nearest first, then most popular. Never empty.
    QList<TmdbPersonSummary> people;
    /// The nearest person's name, as TMDB writes it.
    QString corrected;
};

using PeopleSearchFn =
    std::function<void(const QString& query, Reply<QList<TmdbPersonSummary>> reply)>;

/// The people a misspelled `query` most likely means, or nothing when nobody
/// is near enough. Fails only when every word's search failed.
void closestPeople(PeopleSearchFn search, const QString& query,
                   Reply<std::optional<ClosestPeople>> reply);

}  // namespace halo::core::people
