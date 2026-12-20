#pragma once

#include "history/HistoryRows.h"
#include "models/AppData.h"

#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

namespace halo::app {

/// What the History page draws: every video played, in sections by day, with
/// a tab, a search and removal. Rebuilt whenever the watch history changes.
/// A removal writes tombstones, so the progress is forgotten on every device.
/// GUI thread only.
class HistoryModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    /// 0 all, 1 movies, 2 series, 3 in progress.
    Q_PROPERTY(int view READ view WRITE setView NOTIFY viewChanged FINAL)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged FINAL)
    /// Sections: `{label, count, entries: [...]}`.
    Q_PROPERTY(QVariantList groups READ groups NOTIFY groupsChanged FINAL)
    /// How many rows each tab would show under the same search.
    Q_PROPERTY(QVariantMap counts READ counts NOTIFY groupsChanged FINAL)
    Q_PROPERTY(QString note READ note NOTIFY groupsChanged FINAL)
    Q_PROPERTY(bool failed READ failed NOTIFY groupsChanged FINAL)
    Q_PROPERTY(bool canClear READ canClear NOTIFY groupsChanged FINAL)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged FINAL)

public:
    enum View { All, Movies, Series, InProgress };
    Q_ENUM(View)

    /// The most rows one request carries.
    static constexpr qsizetype kBatchSize = 500;

    explicit HistoryModel(AppData& data, QObject* parent = nullptr);

    [[nodiscard]] int view() const noexcept { return view_; }
    void setView(int view);
    [[nodiscard]] QString query() const { return query_; }
    void setQuery(const QString& query);
    [[nodiscard]] QVariantList groups() const { return groups_; }
    [[nodiscard]] QVariantMap counts() const { return counts_; }
    [[nodiscard]] QString note() const { return note_; }
    [[nodiscard]] bool failed() const noexcept { return failed_; }
    [[nodiscard]] bool canClear() const noexcept;
    [[nodiscard]] bool busy() const noexcept { return busy_; }

    Q_INVOKABLE void refresh();
    /// Holds rebuilds while the player covers the pages (see
    /// `HomeModel::setHeld`). Released, one rebuild catches up.
    void setHeld(bool held);
    /// Forgets one video's progress. The answer is empty or an error message.
    Q_INVOKABLE void remove(const QString& videoId);
    /// Takes a title off Continue watching by forgetting every video of it
    /// (`itemId`, such as `series:tt0903747`): the shelf shows a show by its
    /// latest episode, so forgetting that one alone would bring the one
    /// before it back.
    Q_INVOKABLE void removeTitle(const QString& itemId);
    /// How many videos `removeTitle(itemId)` would forget.
    Q_INVOKABLE int titleCount(const QString& itemId) const;
    /// Forgets everything played.
    Q_INVOKABLE void clear();
    /// How many videos `clear` would forget.
    Q_INVOKABLE int total() const;

signals:
    void viewChanged();
    void queryChanged();
    void groupsChanged();
    void busyChanged();
    /// A removal could not be made; nothing was lost.
    void removalFailed(const QString& message);

private:
    void scheduleRebuild();
    void rebuild();
    void forget(const QList<core::WatchState>& states);

    AppData& data_;
    int view_ = All;
    QString query_;
    QVariantList groups_;
    QVariantMap counts_;
    QString note_;
    bool failed_ = false;
    bool busy_ = false;
    /// Counts removal runs; a run whose account ended is let go, and its
    /// late answers are dropped.
    quint64 run_ = 0;
    bool hasAny_ = false;
    QTimer rebuildTimer_;
    bool held_ = false;
    /// A rebuild was asked for while held.
    bool stale_ = false;
};

}  // namespace halo::app
