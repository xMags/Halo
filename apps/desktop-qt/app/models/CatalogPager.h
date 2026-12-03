#pragma once

#include "models/AppData.h"

#include <QJsonArray>
#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

namespace halo::app {

/// The "See all" grid's data: the titles of one shelf, and, for a catalog that
/// takes `skip`, more pages as the grid is scrolled to its end. A page adds
/// only titles not yet shown that the grid's filter keeps; an empty page, or
/// one the add-on already sent (an add-on that ignores `skip`), ends the
/// paging. GUI thread only.
class CatalogPager : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    Q_PROPERTY(QVariantList items READ items NOTIFY changed FINAL)
    Q_PROPERTY(bool hasMore READ hasMore NOTIFY changed FINAL)
    Q_PROPERTY(bool loadingMore READ loadingMore NOTIFY changed FINAL)

public:
    explicit CatalogPager(AppData& data, QObject* parent = nullptr);

    [[nodiscard]] QVariantList items() const { return items_; }
    [[nodiscard]] bool hasMore() const noexcept { return hasMore_; }
    [[nodiscard]] bool loadingMore() const noexcept { return loading_; }

    /// Starts from a catalog screen of the navigator: `items` (each `{meta,
    /// metaLine?}`) and, when more can be asked for, `more` (`addonId`,
    /// `type`, `id`, `extra`, `firstPage`, `filter`).
    Q_INVOKABLE void start(const QVariantMap& screen);
    Q_INVOKABLE void loadMore();

signals:
    void changed();

private:
    AppData& data_;
    QVariantList items_;
    QJsonArray shown_;
    QJsonArray received_;
    bool hasMore_ = false;
    bool loading_ = false;
    int filter_ = 0;
    QString addonId_;
    QString type_;
    QString id_;
    QMap<QString, QString> extra_;
    quint64 generation_ = 0;
};

}  // namespace halo::app
