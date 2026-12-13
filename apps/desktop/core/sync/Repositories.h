#pragma once

#include "api/Backend.h"
#include "api/Types.h"
#include "sync/Capabilities.h"
#include "sync/ClientSource.h"

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>

#include <deque>
#include <functional>
#include <optional>
#include <variant>

namespace halo::core {

/// Every repository below reads from the account through the client, keeps
/// the last answer, and tells its listeners when it changes. Each has a
/// `reset` for a change of account, after which an answer still in flight for
/// the previous account is dropped. GUI thread only.

/// The account's library: titles added to it, and the tombstones of titles
/// removed, which sync so a removal is never undone by a stale copy.
class LibraryRepository : public QObject {
    Q_OBJECT

public:
    explicit LibraryRepository(BackendSource client, QObject* parent = nullptr);

    /// Everything the server holds, tombstones included.
    [[nodiscard]] const QList<LibraryItem>& all() const noexcept { return items_; }
    /// What is in the library: no tombstones.
    [[nodiscard]] QList<LibraryItem> visible() const;
    [[nodiscard]] bool contains(const QString& id) const;
    [[nodiscard]] bool loaded() const noexcept { return loaded_; }

    /// `movie:tt0111161` for a title (`type:id`).
    [[nodiscard]] static QString itemId(const QString& type, const QString& metaId);
    /// The library entry a title preview makes, stamped `nowMilliseconds`.
    [[nodiscard]] static LibraryItem itemFromMeta(const QJsonObject& meta, qint64 nowMilliseconds);

    void refresh(Reply<std::monostate> reply = nullptr);
    /// Adds or updates items; the server's list replaces ours.
    void upsert(const QList<LibraryItem>& items, Reply<std::monostate> reply = nullptr);
    /// Removes by tombstone (kept on the server so stale copies cannot bring
    /// it back). Unknown ids do nothing.
    void remove(const QString& id, qint64 nowMilliseconds, Reply<std::monostate> reply = nullptr);
    void reset();

signals:
    void changed();

private:
    void adopt(QList<LibraryItem> items);

    BackendSource client_;
    QList<LibraryItem> items_;
    bool loaded_ = false;
    quint64 generation_ = 0;
};

/// The account's watch progress: the server's list, with this device's
/// progress not sent yet laid over it, so a reader never sees an older
/// place than the one kept here (offline, or between reports).
class WatchStateRepository : public QObject {
    Q_OBJECT

public:
    /// The progress staged on this device and not sent yet; empty when none
    /// belongs to the account.
    using PendingSource = std::function<QList<WatchState>()>;

    explicit WatchStateRepository(BackendSource client, PendingSource pending = nullptr,
                                  QObject* parent = nullptr);

    /// `server` with each row of `pending` that is newer laid over it, in
    /// the server's order; rows only `pending` has come after.
    [[nodiscard]] static QList<WatchState> withPending(QList<WatchState> server,
                                                       const QList<WatchState>& pending);

    [[nodiscard]] const QList<WatchState>& all() const noexcept { return states_; }
    [[nodiscard]] std::optional<WatchState> forVideo(const QString& videoId) const;
    [[nodiscard]] bool loaded() const noexcept { return loaded_; }

    void refresh(Reply<std::monostate> reply = nullptr);
    /// Which account the list belongs to: it changes with every `reset`.
    /// Read it when asking the server, and hand it to `adopt`.
    [[nodiscard]] quint64 generation() const noexcept { return generation_; }
    /// Takes the server's list as it came back from a report asked for at
    /// `askedAt`. An answer for an account that has since signed out is
    /// dropped, so it never replaces the next account's list.
    void adopt(QList<WatchState> states, quint64 askedAt);
    /// Lays the progress staged since over the list again.
    void showPending();
    void reset();

signals:
    void changed();

private:
    void take(QList<WatchState> states);
    /// Rebuilds `states_` from `server_` and the pending rows; true when it changed.
    bool rebuild();

    BackendSource client_;
    PendingSource pending_;
    /// The server's list as it last came.
    QList<WatchState> server_;
    QList<WatchState> states_;
    bool loaded_ = false;
    quint64 generation_ = 0;
};

/// The add-ons the account resolves through: the admin's global ones and its own.
class AddonRepository : public QObject {
    Q_OBJECT

public:
    /// `account` answers the admin's calls; it is null without an account.
    AddonRepository(BackendSource client, ClientSource account, QObject* parent = nullptr);

    [[nodiscard]] const AddonsResponse& addons() const noexcept { return addons_; }
    [[nodiscard]] bool loaded() const noexcept { return loaded_; }

    /// The effective resolution order: the admin's global add-ons first, then
    /// the account's own, minus the ones the admin installs for everyone too.
    [[nodiscard]] QList<AddonEntry> effective() const;

    void refresh(Reply<std::monostate> reply = nullptr);
    /// Declares the account's own list; the server's answer replaces ours.
    void setOwn(const QStringList& transportUrls, Reply<std::monostate> reply = nullptr);
    /// Replaces the add-ons installed for every user (an admin's call).
    void setGlobal(const QStringList& transportUrls, Reply<std::monostate> reply = nullptr);
    void reset();

signals:
    void changed();

private:
    BackendSource client_;
    ClientSource account_;
    AddonsResponse addons_;
    bool loaded_ = false;
    quint64 generation_ = 0;
};

/// One catalog a shelf can show, with the add-on that publishes it.
struct BrowsableCatalog {
    QString addonId;
    QString addonName;
    /// The manifest's catalog entry (`type`, `id`, `name`, `extra`, ...).
    QJsonObject catalog;
};

/// The catalogs Home can show as shelves: those that need no input the row
/// does not collect (no required extra, so no search-only catalogs), and only
/// films and series. Hidden catalogs never appear here; the server strips
/// them from the wire manifest.
[[nodiscard]] QList<BrowsableCatalog> browsableCatalogs(const QList<AddonEntry>& addons);

/// What the server offers beyond the shared contract. Until the answer is
/// in, and when the question fails, everything reads as off.
class CapabilitiesRepository : public QObject {
    Q_OBJECT

public:
    explicit CapabilitiesRepository(BackendSource client, QObject* parent = nullptr);

    [[nodiscard]] Capabilities capabilities() const noexcept { return capabilities_; }
    [[nodiscard]] bool loaded() const noexcept { return loaded_; }

    void refresh();
    void reset();

signals:
    void changed();

private:
    BackendSource client_;
    Capabilities capabilities_;
    bool loaded_ = false;
    quint64 generation_ = 0;
};

/// Titles' details, remembered for a while and asked for once at a time: two
/// pages that want the same title share one request.
class MetaCache : public QObject {
    Q_OBJECT

public:
    using Clock = std::function<qint64()>;

    /// How long an answer is trusted, and how many are kept.
    static constexpr qint64 kLifetimeMilliseconds = 10LL * 60 * 1000;
    static constexpr qsizetype kMaxEntries = 200;

    explicit MetaCache(BackendSource client, Clock now = nullptr, QObject* parent = nullptr);

    /// The answer of `GET /meta`, from the cache when fresh.
    void get(const QString& type, const QString& id, Reply<QJsonObject> reply);
    void reset();

private:
    struct Entry {
        QJsonObject meta;
        qint64 at = 0;
    };

    BackendSource client_;
    Clock now_;
    QHash<QString, Entry> entries_;
    std::deque<QString> order_;
    QHash<QString, QList<Reply<QJsonObject>>> inFlight_;
    quint64 generation_ = 0;
};

}  // namespace halo::core
