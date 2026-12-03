#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>
#include <utility>

namespace halo::core {

/// Pure helpers of the title page, from `apps/desktop/src/browse/detail/*.ts`,
/// `format.ts` and `playableVideo.ts`. Titles and videos are the add-on's JSON.

/// `S02E04` for a season and an episode; nothing when either is missing.
[[nodiscard]] std::optional<QString> episodeTag(std::optional<int> season,
                                                std::optional<int> episode);

/// The tag a watch state can print without fetching its meta: `MOVIE` when
/// the video is the title itself, `S02E04` when the id carries
/// `:season:episode` after the meta id, `SERIES` for any other episode id.
[[nodiscard]] QString videoIdTag(const QString& videoId, const QString& metaId);

/// Minutes from an add-on's free-text runtime (`48 min`, `2 h 46 min`, `2h46`,
/// a bare number of minutes). Anything that does not parse is nothing rather
/// than a guess: the value feeds a bitrate estimate.
[[nodiscard]] std::optional<int> runtimeMinutes(const QString& runtime);

/// `2 h 30 min` from an add-on's `150 min`; its own text when not minutes.
[[nodiscard]] std::optional<QString> formatRuntime(const QString& runtime);

/// `18 July 2025` from an ISO date; nothing when it does not parse.
[[nodiscard]] std::optional<QString> formatReleaseDate(const QString& released);

/// A person on the cast row: the part they play, or their crew role.
struct Credit {
    QString name;
    std::optional<QString> role;
    std::optional<QString> photo;
    /// The person's TMDB id when the cast entry gave a valid one.
    std::optional<qint64> tmdbId;

    friend bool operator==(const Credit&, const Credit&) = default;
};

/// A cast entry's TMDB id: the server's `tmdbId`, else the add-on's own
/// numeric `id`. Anything that is not a positive whole number is none.
[[nodiscard]] std::optional<qint64> castTmdbId(const QJsonObject& person);

/// The cast row: the add-on's pictured cast when it sends one (TMDB), else
/// the plain names every add-on has; the directors close the row either way.
/// A name appears once, at its first credit.
[[nodiscard]] QList<Credit> creditsOf(const QJsonObject& meta);

/// Where a cast card leads without people search.
[[nodiscard]] QString personSearchUrl(const QString& name);

/// The title's trailer on YouTube, from the add-on's trailer streams or its
/// older trailer list. The id comes from an add-on, so it is checked before
/// it becomes a URL the browser opens.
[[nodiscard]] std::optional<QString> trailerUrl(const QJsonObject& meta);

/// The About panel's rows, in reading order; facts not sent are left out.
[[nodiscard]] QList<std::pair<QString, QString>> aboutRows(const QJsonObject& meta);

/// Above this many episodes a season is shown a page at a time.
inline constexpr int kEpisodePageSize = 25;

struct EpisodePage {
    /// "Episodes 1-50", by the episodes' own numbers where they have them.
    QString label;
    QJsonArray episodes;
};

[[nodiscard]] QList<EpisodePage> episodePages(const QJsonArray& episodes,
                                              int size = kEpisodePageSize);

/// The page holding `videoId`, or the first page when no page does.
[[nodiscard]] int pageContaining(const QList<EpisodePage>& pages, const QString& videoId);

/// The video id a film's sources, progress and download are looked up by: the
/// add-on's `behaviorHints.defaultVideoId` when it names one, else the id.
[[nodiscard]] QString movieVideoId(const QJsonObject& meta);

/// Whether a film can be played from a catalog card as it is: its id is
/// already the one stream add-ons look up (IMDb), or the card names the video.
[[nodiscard]] bool playableFromPreview(const QJsonObject& meta);

}  // namespace halo::core
