#pragma once

#include "async/Reply.h"
#include "sync/ClientSource.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QObject>
#include <QString>

#include <deque>
#include <functional>

namespace halo::core {

/// What the shelves need to ask for a catalog: the add-on (by its opaque id),
/// the kind and id of the catalog, and the extras it is asked with.
struct CatalogRequest {
    QString addonId;
    QString type;
    QString id;
    QMap<QString, QString> extra;

    /// One key per distinct question: a plain catalog and the same catalog
    /// narrowed to a language are different answers.
    [[nodiscard]] QString key() const;
};

/// Catalog pages, remembered for ten minutes and asked for once at a time: a
/// shelf and the featured picker that reads every shelf share one request. The
/// answer is the catalog's titles (`metas`) as the client returned them, with
/// add-on actions already filtered out. GUI thread only.
class CatalogCache : public QObject {
    Q_OBJECT

public:
    using Clock = std::function<qint64()>;

    static constexpr qint64 kLifetimeMilliseconds = 10LL * 60 * 1000;
    static constexpr qsizetype kMaxEntries = 100;

    explicit CatalogCache(BackendSource client, Clock now = nullptr, QObject* parent = nullptr);

    /// The answer when it is in the cache and fresh, else nothing.
    [[nodiscard]] std::optional<QJsonArray> cached(const CatalogRequest& request) const;
    /// Whether this catalog was asked for and has not answered yet.
    [[nodiscard]] bool pending(const CatalogRequest& request) const;
    /// Whether the last answer for this catalog was a failure.
    [[nodiscard]] bool failed(const CatalogRequest& request) const;

    /// Asks for the catalog's first page (or the cached answer).
    void get(const CatalogRequest& request, Reply<QJsonArray> reply);
    /// A later page: `skip` titles in. Never cached.
    void page(const CatalogRequest& request, qsizetype skip, Reply<QJsonArray> reply);
    void reset();

signals:
    /// Some catalog answered, or failed.
    void changed();

private:
    struct Entry {
        QJsonArray metas;
        qint64 at = 0;
    };

    BackendSource client_;
    Clock now_;
    QHash<QString, Entry> entries_;
    QHash<QString, QString> failures_;
    std::deque<QString> order_;
    QHash<QString, QList<Reply<QJsonArray>>> inFlight_;
    quint64 generation_ = 0;
};

}  // namespace halo::core
