#include "history/WatchMarks.h"

#include "api/Bounded.h"

#include <algorithm>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// The display fields of a row, never blanked by a newer one, and a time
/// strictly after the row it replaces.
WatchState rowBase(const WatchMarkTarget& target, const std::optional<WatchState>& existing,
                   qint64 now) {
    WatchState row;
    row.videoId = target.videoId;
    row.itemId = target.itemId;
    // The server rejects an empty name.
    if (!target.name.isEmpty()) {
        row.name = target.name;
    } else if (existing.has_value()) {
        row.name = existing->name;
    }
    if (target.poster.has_value()) {
        row.poster = target.poster;
    } else if (existing.has_value()) {
        row.poster = existing->poster;
    }
    row.updatedAt = std::max(now, (existing.has_value() ? existing->updatedAt : 0) + 1);
    return row;
}

std::optional<int> numberOf(const QJsonObject& video, const QString& key) {
    const QJsonValue value = video.value(key);
    return value.isDouble() ? boundedCast<int>(value.toDouble()) : std::nullopt;
}

}  // namespace

WatchState watchedRow(const WatchMarkTarget& target, const std::optional<WatchState>& existing,
                      std::optional<double> runtimeSec, qint64 now) {
    WatchState row = rowBase(target, existing, now);
    const double duration = existing.has_value() && existing->durationSec > 0
                                ? existing->durationSec
                                : runtimeSec.value_or(0.0);
    row.positionSec = duration;
    row.durationSec = duration;
    row.watched = true;
    return row;
}

WatchState unwatchedRow(const WatchMarkTarget& target, const std::optional<WatchState>& existing,
                        qint64 now) {
    WatchState row = rowBase(target, existing, now);
    row.positionSec = 0.0;
    row.durationSec = 0.0;
    row.watched = false;
    return row;
}

QList<QJsonObject> earlierEpisodes(const QList<QJsonObject>& videos, const QJsonObject& video) {
    const int season = numberOf(video, u"season"_s).value_or(0);
    const std::optional<int> episode = numberOf(video, u"episode"_s);
    if (!episode.has_value()) {
        return {};
    }
    QList<QJsonObject> earlier;
    for (const QJsonObject& other : videos) {
        const std::optional<int> otherEpisode = numberOf(other, u"episode"_s);
        if (other.value(u"id"_s) == video.value(u"id"_s) || !otherEpisode.has_value()) {
            continue;
        }
        const int otherSeason = numberOf(other, u"season"_s).value_or(0);
        bool before = false;
        if (season == 0) {
            before = otherSeason == 0 && *otherEpisode < *episode;
        } else if (otherSeason != 0) {
            before = otherSeason < season || (otherSeason == season && *otherEpisode < *episode);
        }
        if (before) {
            earlier.append(other);
        }
    }
    std::ranges::stable_sort(earlier, [](const QJsonObject& a, const QJsonObject& b) {
        const int seasonA = numberOf(a, u"season"_s).value_or(0);
        const int seasonB = numberOf(b, u"season"_s).value_or(0);
        if (seasonA != seasonB) {
            return seasonA < seasonB;
        }
        return numberOf(a, u"episode"_s).value_or(0) < numberOf(b, u"episode"_s).value_or(0);
    });
    return earlier;
}

QList<WatchState> watchedRowsInOrder(const QList<WatchMarkTarget>& targets,
                                     const QHash<QString, WatchState>& existing,
                                     std::optional<double> runtimeSec, qint64 now) {
    QList<WatchState> rows;
    qint64 stamp = now;
    for (const WatchMarkTarget& target : targets) {
        std::optional<WatchState> current;
        if (const auto found = existing.constFind(target.videoId); found != existing.constEnd()) {
            current = found.value();
        }
        const WatchState row = watchedRow(target, current, runtimeSec, stamp);
        stamp = row.updatedAt + 1;
        rows.append(row);
    }
    return rows;
}

bool hasWatchProgress(const WatchState& state) {
    return state.watched || state.positionSec > 0;
}

}  // namespace halo::core
