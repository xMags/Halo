#include "models/HistoryModel.h"

#include "browse/DetailFacts.h"

#include <QDateTime>
#include <QLocale>
#include <QSet>

#include <algorithm>
#include <functional>
#include <memory>
#include <utility>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

core::HistoryView viewOf(int view) {
    switch (view) {
    case HistoryModel::Movies:
        return core::HistoryView::Movie;
    case HistoryModel::Series:
        return core::HistoryView::Series;
    case HistoryModel::InProgress:
        return core::HistoryView::InProgress;
    default:
        return core::HistoryView::All;
    }
}

QVariantMap entryOf(const core::HistoryEntry& entry, const QDateTime& now) {
    const QDateTime played = QDateTime::fromMSecsSinceEpoch(entry.updatedAt);
    return {{u"videoId"_s, entry.videoId},
            {u"itemId"_s, entry.itemId},
            {u"type"_s, entry.type},
            {u"metaId"_s, entry.metaId},
            {u"name"_s, entry.name},
            {u"poster"_s, entry.poster.value_or(QString())},
            {u"tag"_s, core::episodeLabel(core::videoIdTag(entry.videoId, entry.metaId))},
            {u"stateText"_s, core::historyStateText(entry)},
            {u"progress"_s, core::historyProgress(entry)},
            {u"showsProgress"_s, !entry.finished && entry.durationSec > 0.0},
            {u"finished"_s, entry.finished},
            {u"positionSec"_s, entry.positionSec},
            {u"durationSec"_s, entry.durationSec},
            {u"time"_s, core::historyTime(entry.updatedAt, now)},
            {u"played"_s, QLocale().toString(played, QLocale::LongFormat)}};
}

}  // namespace

HistoryModel::HistoryModel(AppData& data, QObject* parent) : QObject(parent), data_(data) {
    rebuildTimer_.setSingleShot(true);
    rebuildTimer_.setInterval(0);
    connect(&rebuildTimer_, &QTimer::timeout, this, &HistoryModel::rebuild);
    connect(&data_.watchStates, &core::WatchStateRepository::changed, this,
            &HistoryModel::scheduleRebuild);
    connect(&data_.library, &core::LibraryRepository::changed, this,
            &HistoryModel::scheduleRebuild);
    // A removal under way belonged to the account that is ending: the next
    // account neither hears how it ended nor waits for it.
    connect(&data_, &AppData::accountEnding, this, [this] {
        ++run_;
        if (busy_) {
            busy_ = false;
            emit busyChanged();
        }
    });
    scheduleRebuild();
}

void HistoryModel::setView(int view) {
    if (view_ == view) {
        return;
    }
    view_ = view;
    emit viewChanged();
    scheduleRebuild();
}

void HistoryModel::setQuery(const QString& query) {
    if (query_ == query) {
        return;
    }
    query_ = query;
    emit queryChanged();
    scheduleRebuild();
}

bool HistoryModel::canClear() const noexcept {
    return data_.watchStates.loaded() && !failed_ && hasAny_ && !busy_;
}

int HistoryModel::total() const {
    return static_cast<int>(data_.watchStates.all().size());
}

void HistoryModel::refresh() {
    data_.library.refresh();
    data_.watchStates.refresh([this](core::Result<std::monostate> answer) {
        failed_ = !answer.has_value();
        scheduleRebuild();
    });
}

void HistoryModel::scheduleRebuild() {
    if (held_) {
        stale_ = true;
        return;
    }
    rebuildTimer_.start();
}

void HistoryModel::setHeld(bool held) {
    if (held_ == held) {
        return;
    }
    held_ = held;
    if (held_) {
        // A rebuild already queued waits too.
        if (rebuildTimer_.isActive()) {
            rebuildTimer_.stop();
            stale_ = true;
        }
        return;
    }
    if (std::exchange(stale_, false)) {
        scheduleRebuild();
    }
}

void HistoryModel::rebuild() {
    const QDateTime now = QDateTime::currentDateTime();
    // One build serves every tab: the counts are of what each would show
    // under the same search.
    const QList<core::HistoryEntry> built =
        core::buildHistory(data_.watchStates.all(), data_.library.all(), core::HomeFilter::All);
    const QList<core::HistoryEntry> matching = core::searchHistory(built, query_);
    const core::HistoryCounts counts = core::countHistoryViews(matching);
    counts_ = {{u"all"_s, counts.all},
               {u"movie"_s, counts.movie},
               {u"series"_s, counts.series},
               {u"inProgress"_s, counts.inProgress}};
    const QList<core::HistoryGroup> groups =
        core::groupHistory(core::filterHistoryView(matching, viewOf(view_)), now);
    groups_.clear();
    for (const core::HistoryGroup& group : groups) {
        QVariantList entries;
        for (const core::HistoryEntry& entry : group.entries) {
            entries.append(entryOf(entry, now));
        }
        groups_.append(
            QVariantMap{{u"label"_s, group.label},
                        {u"count"_s, core::historyTitleCount(static_cast<int>(entries.size()))},
                        {u"entries"_s, entries}});
    }
    hasAny_ = !built.isEmpty();
    core::HistoryNoteInput input;
    input.loading = !data_.watchStates.loaded() && !failed_;
    input.failed = failed_;
    input.hasAny = hasAny_;
    input.groupsEmpty = groups.isEmpty();
    input.query = query_;
    input.view = viewOf(view_);
    note_ = core::historyNote(input).value_or(QString());
    emit groupsChanged();
}

void HistoryModel::remove(const QString& videoId) {
    QList<core::WatchState> rows;
    for (const core::WatchState& state : data_.watchStates.all()) {
        if (state.videoId == videoId) {
            rows.append(state);
        }
    }
    forget(rows);
}

void HistoryModel::removeTitle(const QString& itemId) {
    QList<core::WatchState> rows;
    for (const core::WatchState& state : data_.watchStates.all()) {
        if (state.itemId == itemId) {
            rows.append(state);
        }
    }
    forget(rows);
}

int HistoryModel::titleCount(const QString& itemId) const {
    return static_cast<int>(
        std::ranges::count(data_.watchStates.all(), itemId, &core::WatchState::itemId));
}

void HistoryModel::clear() {
    forget(data_.watchStates.all());
}

void HistoryModel::forget(const QList<core::WatchState>& states) {
    core::Backend* const client = data_.backend();
    if (client == nullptr || states.isEmpty() || busy_) {
        return;
    }
    const QList<core::WatchState> rows =
        core::removedRows(states, QDateTime::currentMSecsSinceEpoch());
    busy_ = true;
    emit busyChanged();
    emit groupsChanged();
    // Sent in batches, one after another; a server that does not know
    // removals stores the rows and sends them straight back, which is
    // reported instead of being taken for success.
    struct Run {
        QList<core::WatchState> rows;
        qsizetype next = 0;
        QSet<QString> removed;
    };
    auto run = std::make_shared<Run>();
    run->rows = rows;
    for (const core::WatchState& row : rows) {
        run->removed.insert(row.videoId);
    }
    auto step = std::make_shared<std::function<void()>>();
    const quint64 turn = ++run_;
    const auto finish = [this, turn](const QString& error) {
        if (turn != run_) {
            return;
        }
        busy_ = false;
        emit busyChanged();
        scheduleRebuild();
        if (!error.isEmpty()) {
            emit removalFailed(error);
        }
    };
    // The run belongs to the account it started under: another one signed in
    // meanwhile must not receive the rest of it.
    const quint64 account = data_.watchStates.generation();
    // The step holds itself only weakly: a strong hold would keep it, and
    // everything it captures, alive for good. What keeps it alive is the
    // caller below and then each request still on its way.
    *step = [this, run, weakStep = std::weak_ptr(step), finish, account, turn]() {
        const std::shared_ptr<std::function<void()>> step = weakStep.lock();
        if (step == nullptr) {
            return;
        }
        core::Backend* const current = data_.backend();
        if (current == nullptr || account != data_.watchStates.generation()) {
            finish(tr("You are signed out."));
            return;
        }
        const QList<core::WatchState> batch = run->rows.mid(run->next, kBatchSize);
        run->next += batch.size();
        const bool last = run->next >= run->rows.size();
        static_cast<void>(current->putWatchStates(
            batch,
            [this, run, step, finish, last, account,
             turn](core::Result<QList<core::WatchState>> answer) {
                if (turn != run_) {
                    return;
                }
                if (!answer.has_value()) {
                    finish(answer.error().message);
                    return;
                }
                if (!last) {
                    (*step)();
                    return;
                }
                const bool echoed =
                    std::ranges::any_of(*answer, [&run](const core::WatchState& state) {
                        return run->removed.contains(state.videoId);
                    });
                // The list is adopted either way: it is what the server holds.
                data_.watchStates.adopt(*answer, account);
                finish(echoed
                           ? tr("Your Halo server cannot remove history yet. Nothing was lost; it "
                                "needs updating first.")
                           : QString());
            }));
    };
    (*step)();
}

}  // namespace halo::app
