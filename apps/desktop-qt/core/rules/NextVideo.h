#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include <optional>

namespace halo::core {

/// The episode that follows `currentVideoId` in playback order: seasons
/// ascending with specials (season 0) after every regular season, episodes
/// ascending within a season. When any video lacks a season or an episode
/// number the given order stays (real metas number every video or none).
///
/// Nothing when the current video is not listed, is the last one, or its
/// follower has a release date after `nowMilliseconds` (Unix time): meta
/// add-ons list episodes that have not aired, and "next" must never point at
/// one without streams. A release date that is not a date counts as aired.
///
/// The same rule as `packages/core/src/addon/nextVideo.ts`, held to
/// `packages/core/test/vectors/next-video.json`.
[[nodiscard]] std::optional<QJsonObject> nextVideo(const QJsonArray& videos,
                                                   const QString& currentVideoId,
                                                   qint64 nowMilliseconds);

}  // namespace halo::core
