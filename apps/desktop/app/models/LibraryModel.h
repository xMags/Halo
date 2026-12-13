#pragma once

#include "models/AppData.h"

#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

namespace halo::app {

/// What the Library page draws: the saved titles, filtered by kind and sorted.
/// Rebuilt from the account's data whenever it changes. GUI thread only.
class LibraryModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    /// 0 all, 1 movies, 2 series.
    Q_PROPERTY(int filter READ filter WRITE setFilter NOTIFY filterChanged FINAL)
    /// 0 recently added, 1 title A to Z, 2 recently watched.
    Q_PROPERTY(int sort READ sort WRITE setSort NOTIFY sortChanged FINAL)
    Q_PROPERTY(QVariantList items READ items NOTIFY itemsChanged FINAL)
    /// `all`, `movie` and `series`: how many titles each filter would show.
    Q_PROPERTY(QVariantMap counts READ counts NOTIFY itemsChanged FINAL)
    Q_PROPERTY(bool loading READ loading NOTIFY itemsChanged FINAL)
    /// The line shown in place of the grid, or empty.
    Q_PROPERTY(QString note READ note NOTIFY itemsChanged FINAL)

public:
    enum Filter { All, Movies, Series };
    Q_ENUM(Filter)
    enum Sort { RecentlyAdded, TitleAZ, RecentlyWatched };
    Q_ENUM(Sort)

    explicit LibraryModel(AppData& data, QObject* parent = nullptr);

    [[nodiscard]] int filter() const noexcept { return filter_; }
    void setFilter(int filter);
    [[nodiscard]] int sort() const noexcept { return sort_; }
    void setSort(int sort);
    [[nodiscard]] QVariantList items() const { return items_; }
    [[nodiscard]] QVariantMap counts() const { return counts_; }
    [[nodiscard]] bool loading() const noexcept { return loading_; }
    [[nodiscard]] QString note() const { return note_; }

    /// Asks the server again; called when the page is shown.
    Q_INVOKABLE void refresh();
    /// Whether a title is saved, and saving or removing it from a preview
    /// (`type`, `id`, `name`, `poster`), as a poster's menu does.
    Q_INVOKABLE bool contains(const QVariantMap& meta) const;
    Q_INVOKABLE void toggle(const QVariantMap& meta);

signals:
    void filterChanged();
    void sortChanged();
    void itemsChanged();

private:
    void scheduleRebuild();
    void rebuild();

    AppData& data_;
    int filter_ = All;
    int sort_ = RecentlyAdded;
    QVariantList items_;
    QVariantMap counts_;
    bool loading_ = true;
    QString note_;
    QTimer rebuildTimer_;
};

}  // namespace halo::app
