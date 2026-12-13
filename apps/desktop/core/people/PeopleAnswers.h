#pragma once

#include "people/TmdbClient.h"

#include <QJsonObject>
#include <QString>

#include <functional>

namespace halo::core::people {

/// The answers of the people and lookup routes (`GET /people/search`,
/// `GET /people/:tmdbId`, `GET /lookup`): validation, statuses and bodies as
/// the server sends them. Halo without an account builds the same bodies on
/// this PC, so the app reads both through `PeopleReaders`.
///
/// The same rules as `packages/core/src/people/answers.ts`.

struct RouteAnswer {
    /// 200, 400, 404 or 502.
    int status = 200;
    QJsonObject body;
};

using AnswerReply = std::function<void(RouteAnswer)>;

/// `GET /people/search?q=`: the people named so, or the ones a misspelling
/// most likely means with the name they were found under.
void peopleSearchAnswer(const TmdbClient& client, const QString& rawQuery, AnswerReply reply);

/// `GET /people/:tmdbId`: the person, their credits with IMDb ids, and
/// whether some could not be mapped in time.
void personAnswer(const TmdbClient& client, const QString& rawId, AnswerReply reply);

/// `GET /lookup?source=&id=`: a pasted IMDb or TVDB link, as the title or
/// person it names. A title is answered with its IMDb id; one without an
/// IMDb id is not found, since the app could neither open nor play it.
void lookupAnswer(const TmdbClient& client, const QString& source, const QString& rawId,
                  AnswerReply reply);

}  // namespace halo::core::people
