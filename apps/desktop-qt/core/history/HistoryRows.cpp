#include "history/HistoryRows.h"

#include "api/Bounded.h"
#include "api/Types.h"

#include <QHash>
#include <QLocale>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <limits>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

QDate localDate(qint64 timestamp) {
    return QDateTime::fromMSecsSinceEpoch(timestamp).toLocalTime().date();
}

QString foldForSearch(const QString& text) {
    const QString decomposed = text.normalized(QString::NormalizationForm_D);
    QString folded;
    folded.reserve(decomposed.size());
    for (const QChar character : decomposed) {
        const QChar::Category category = character.category();
        if (category == QChar::Mark_NonSpacing || category == QChar::Mark_SpacingCombining ||
            category == QChar::Mark_Enclosing) {
            continue;
        }
        folded.append(character);
    }
    return folded.toLower();
}

bool showsIn(const HistoryEntry& entry, HistoryView view) {
    switch (view) {
    case HistoryView::InProgress:
        return !entry.finished;
    case HistoryView::Movie:
        return matchesHomeFilter(HomeFilter::Movie, entry.type);
    case HistoryView::Series:
        return matchesHomeFilter(HomeFilter::Series, entry.type);
    case HistoryView::All:
        break;
    }
    return true;
}

QString groupLabel(qint64 timestamp, const QDate& today) {
    const QDate day = localDate(timestamp);
    const qint64 daysAgo = day.daysTo(today);
    if (daysAgo <= 0) {
        return u"Today"_s;
    }
    if (daysAgo == 1) {
        return u"Yesterday"_s;
    }
    if (daysAgo < 7) {
        return u"Earlier this week"_s;
    }
    return QLocale().toString(day, u"MMMM yyyy"_s);
}

}  // namespace

QString formatTimeLeft(double positionSec, double durationSec) {
    const double remaining = std::max(0.0, durationSec - positionSec);
    if (remaining < 60.0) {
        return u"under a min left"_s;
    }
    const int minutes = boundedCast<int>(std::round(remaining / 60.0))
                            .value_or(std::numeric_limits<int>::max());
    if (minutes < 60) {
        return u"%1 min left"_s.arg(minutes);
    }
    const int hours = minutes / 60;
    const int rest = minutes % 60;
    return rest == 0 ? u"%1 h left"_s.arg(hours) : u"%1 h %2 min left"_s.arg(hours).arg(rest);
}

QList<HistoryEntry> buildHistory(const QList<WatchState>& watchStates,
                                 const QList<LibraryItem>& library, HomeFilter filter) {
    QHash<QString, const LibraryItem*> libraryById;
    for (const LibraryItem& item : library) {
        if (!item.removedAt.has_value()) {
            libraryById.insert(item.id, &item);
        }
    }
    QList<WatchState> sorted = watchStates;
    std::ranges::stable_sort(
        sorted, [](const WatchState& a, const WatchState& b) { return a.updatedAt > b.updatedAt; });
    QList<HistoryEntry> entries;
    for (const WatchState& row : sorted) {
        if (row.removedAt.has_value()) {
            continue;
        }
        const LibraryItem* const saved = libraryById.value(row.itemId, nullptr);
        std::optional<QString> name = row.name;
        if (!name.has_value() && saved != nullptr) {
            name = saved->name;
        }
        const QString type = itemType(row.itemId);
        if (!name.has_value() || name->isEmpty() || !matchesHomeFilter(filter, type)) {
            continue;
        }
        HistoryEntry entry;
        entry.itemId = row.itemId;
        entry.type = type;
        entry.metaId = itemMetaId(row.itemId);
        entry.videoId = row.videoId;
        entry.name = *name;
        entry.poster = row.poster.has_value() ? row.poster
                       : saved != nullptr     ? saved->poster
                                              : std::nullopt;
        entry.positionSec = row.positionSec;
        entry.durationSec = row.durationSec;
        entry.finished = isFinishedWatchState(row);
        entry.updatedAt = row.updatedAt;
        entries.append(entry);
    }
    return entries;
}

QList<HistoryGroup> groupHistory(const QList<HistoryEntry>& entries, const QDateTime& now) {
    const QDate today = now.toLocalTime().date();
    QList<HistoryGroup> groups;
    for (const HistoryEntry& entry : entries) {
        const QString label = groupLabel(entry.updatedAt, today);
        if (!groups.isEmpty() && groups.last().label == label) {
            groups.last().entries.append(entry);
        } else {
            groups.append(HistoryGroup{label, {entry}});
        }
    }
    return groups;
}

QString historyTime(qint64 timestamp, const QDateTime& now) {
    const QDate today = now.toLocalTime().date();
    const QDateTime moment = QDateTime::fromMSecsSinceEpoch(timestamp).toLocalTime();
    const qint64 daysAgo = moment.date().daysTo(today);
    const QLocale locale;
    if (daysAgo <= 1) {
        return locale.toString(moment.time(), QLocale::ShortFormat);
    }
    if (daysAgo < 7) {
        return locale.dayName(moment.date().dayOfWeek(), QLocale::LongFormat);
    }
    return locale.toString(moment.date(), u"d MMM"_s);
}

QList<HistoryEntry> searchHistory(const QList<HistoryEntry>& entries, const QString& query) {
    const QStringList words = foldForSearch(query).split(QChar::Space, Qt::SkipEmptyParts);
    if (words.isEmpty()) {
        return entries;
    }
    QList<HistoryEntry> matching;
    for (const HistoryEntry& entry : entries) {
        const QString name = foldForSearch(entry.name);
        const bool every = std::ranges::all_of(
            words, [&name](const QString& word) { return name.contains(word); });
        if (every) {
            matching.append(entry);
        }
    }
    return matching;
}

QList<HistoryEntry> filterHistoryView(const QList<HistoryEntry>& entries, HistoryView view) {
    QList<HistoryEntry> shown;
    for (const HistoryEntry& entry : entries) {
        if (showsIn(entry, view)) {
            shown.append(entry);
        }
    }
    return shown;
}

HistoryCounts countHistoryViews(const QList<HistoryEntry>& entries) {
    HistoryCounts counts;
    for (const HistoryEntry& entry : entries) {
        counts.all += showsIn(entry, HistoryView::All) ? 1 : 0;
        counts.movie += showsIn(entry, HistoryView::Movie) ? 1 : 0;
        counts.series += showsIn(entry, HistoryView::Series) ? 1 : 0;
        counts.inProgress += showsIn(entry, HistoryView::InProgress) ? 1 : 0;
    }
    return counts;
}

QString historyTitleCount(int count) {
    return u"%1 %2"_s.arg(count).arg(count == 1 ? u"title"_s : u"titles"_s);
}

QString historyStateText(const HistoryEntry& entry) {
    if (entry.finished) {
        return u"Watched"_s;
    }
    if (entry.durationSec > 0.0) {
        return formatTimeLeft(entry.positionSec, entry.durationSec);
    }
    return u"Started"_s;
}

double historyProgress(const HistoryEntry& entry) {
    if (entry.finished || !(entry.durationSec > 0.0)) {
        return 0.0;
    }
    const double fraction = entry.positionSec / entry.durationSec;
    return std::isfinite(fraction) ? std::clamp(fraction, 0.0, 1.0) : 0.0;
}

std::optional<QString> historyNote(const HistoryNoteInput& input) {
    if (input.loading) {
        return u"Loading your history…"_s;
    }
    if (input.failed) {
        return std::nullopt;
    }
    if (!input.hasAny) {
        return u"Nothing watched yet. What you play shows up here."_s;
    }
    if (!input.groupsEmpty) {
        return std::nullopt;
    }
    const QString trimmed = input.query.trimmed();
    if (!trimmed.isEmpty()) {
        return u"Nothing in your history matches “%1”."_s.arg(trimmed);
    }
    if (input.view == HistoryView::InProgress) {
        return u"Nothing in progress. Everything you started is finished."_s;
    }
    return input.view == HistoryView::Movie ? u"No movies in your history."_s
                                            : u"No series in your history."_s;
}

QList<WatchState> removedRows(const QList<WatchState>& states, qint64 now) {
    QList<WatchState> rows = states;
    for (WatchState& row : rows) {
        row.removedAt = now;
        row.updatedAt = now;
    }
    return rows;
}

}  // namespace halo::core
