#pragma once

#include "api/Types.h"

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <optional>

namespace halo::core {

/// The video a mark is about, with the display fields its row carries.
struct WatchMarkTarget {
    QString videoId;
    QString itemId;
    /// The show's name for an episode, the title for a film: what the
    /// continue shelf prints.
    QString name;
    std::optional<QString> poster;
};

/// The row "Mark as watched" writes. A measured duration is kept; otherwise
/// the add-on's runtime stands in, and with neither the duration stays 0,
/// which every reader takes as "length unknown". It is never invented. The
/// row is always strictly newer than the one it replaces. The same rules as
/// the retired Tauri client's `src/browse/watchMarks.ts`.
[[nodiscard]] WatchState watchedRow(const WatchMarkTarget& target,
                                    const std::optional<WatchState>& existing,
                                    std::optional<double> runtimeSec, qint64 now);

/// The row "Mark as unwatched" writes: it keeps the video in the history but
/// reads as "never started" everywhere (no position, no length).
[[nodiscard]] WatchState unwatchedRow(const WatchMarkTarget& target,
                                      const std::optional<WatchState>& existing, qint64 now);

/// The episodes before `video`, first to last: every numbered episode of an
/// earlier season and the earlier ones of its own. Specials (season 0) only
/// count before another special. `videos` and the answer hold objects with
/// `id`, `season` and `episode`.
[[nodiscard]] QList<QJsonObject> earlierEpisodes(const QList<QJsonObject>& videos,
                                                 const QJsonObject& video);

/// Rows marking several videos watched at once, given first to last. Each is
/// stamped strictly later than the one before it, so the continue shelf lands
/// after the last of them.
[[nodiscard]] QList<WatchState> watchedRowsInOrder(const QList<WatchMarkTarget>& targets,
                                                   const QHash<QString, WatchState>& existing,
                                                   std::optional<double> runtimeSec, qint64 now);

/// Whether a row records any viewing at all, as opposed to an unwatched mark.
[[nodiscard]] bool hasWatchProgress(const WatchState& state);

}  // namespace halo::core
