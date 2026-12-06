#pragma once

#include "api/Types.h"
#include "browse/HomeRows.h"

#include <QDateTime>
#include <QList>
#include <QString>

#include <optional>

namespace halo::core {

/// The History page's rows: every video played, newest first, one row per
/// video (each episode of a show on its own line), read from the synced watch
/// history only. The saved library only lends a name or poster to rows
/// written before they carried their own. The same rules as
/// the retired Tauri client's `src/history/historyRows.ts`.

struct HistoryEntry {
    QString itemId;
    QString type;
    QString metaId;
    QString videoId;
    QString name;
    std::optional<QString> poster;
    double positionSec = 0.0;
    double durationSec = 0.0;
    /// Watched, or so close to the end that nothing is left to return to.
    bool finished = false;
    /// When it was last played, epoch milliseconds.
    qint64 updatedAt = 0;
};

struct HistoryGroup {
    QString label;
    QList<HistoryEntry> entries;
};

/// The page's tabs: the two media types, and what is not finished yet.
enum class HistoryView { All, Movie, Series, InProgress };

struct HistoryCounts {
    int all = 0;
    int movie = 0;
    int series = 0;
    int inProgress = 0;

    friend bool operator==(const HistoryCounts&, const HistoryCounts&) = default;
};

/// `18 min left`: the remaining-time chip on cards and resume buttons.
[[nodiscard]] QString formatTimeLeft(double positionSec, double durationSec);

/// Watch rows as history entries, newest first. A row nothing names is left out.
/// A removed row (tombstone) is left out as well.
[[nodiscard]] QList<HistoryEntry> buildHistory(const QList<WatchState>& watchStates,
                                               const QList<LibraryItem>& library,
                                               HomeFilter filter);

/// Splits newest-first entries into the page's sections by the viewer's local
/// calendar: Today, Yesterday, Earlier this week (the five days before), then
/// one section per month ("October 2026").
[[nodiscard]] QList<HistoryGroup> groupHistory(const QList<HistoryEntry>& entries,
                                               const QDateTime& now);

/// When an entry was played, as its row prints it: the time of day within the
/// last two days, the weekday within the week, the date before that.
[[nodiscard]] QString historyTime(qint64 timestamp, const QDateTime& now);

/// The entries whose title contains every word of `query`, ignoring case and
/// accents, so "spider verse" finds "Spider-Man: Across the Spider-Verse".
[[nodiscard]] QList<HistoryEntry> searchHistory(const QList<HistoryEntry>& entries,
                                                const QString& query);

[[nodiscard]] QList<HistoryEntry> filterHistoryView(const QList<HistoryEntry>& entries,
                                                    HistoryView view);

/// How many rows each tab would show under the same search.
[[nodiscard]] HistoryCounts countHistoryViews(const QList<HistoryEntry>& entries);

/// The count under a section's heading.
[[nodiscard]] QString historyTitleCount(int count);

/// A row's state beside its tag: watched, the time left, or only that it began.
[[nodiscard]] QString historyStateText(const HistoryEntry& entry);

/// How far through an unfinished video of known length, 0 to 1.
[[nodiscard]] double historyProgress(const HistoryEntry& entry);

struct HistoryNoteInput {
    bool loading = false;
    bool failed = false;
    bool hasAny = false;
    bool groupsEmpty = false;
    QString query;
    HistoryView view = HistoryView::All;
};

/// The line shown in place of the sections, or nothing when the sections say
/// enough. A failed load has its own error bar, so it has no note.
[[nodiscard]] std::optional<QString> historyNote(const HistoryNoteInput& input);

/// Tombstones for `states`: the rows with `removedAt` and `updatedAt` set to `now`.
[[nodiscard]] QList<WatchState> removedRows(const QList<WatchState>& states, qint64 now);

}  // namespace halo::core
