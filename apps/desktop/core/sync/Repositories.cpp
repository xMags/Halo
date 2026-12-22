#include "sync/Repositories.h"

#include "addons/TurnedOffAddons.h"
#include "browse/HomeRows.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonValue>
#include <QTimer>

#include <algorithm>

#include <utility>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// Reports `error` from the event loop, as every answer is.
void failLater(QObject* context, const Reply<std::monostate>& reply, Error error) {
    if (!reply) {
        return;
    }
    QTimer::singleShot(0, context,
                       [reply, error = std::move(error)] { reply(std::unexpected(error)); });
}

Error signedOut() {
    return Error{ErrorKind::Unauthorized, u"not signed in"_s};
}

/// Passes a result on to an optional reply, dropping the value.
void finish(const Reply<std::monostate>& reply, const Result<std::monostate>& result) {
    if (reply) {
        reply(result);
    }
}

}  // namespace

// ---------------------------------------------------------------- Library

LibraryRepository::LibraryRepository(BackendSource client, QObject* parent)
    : QObject(parent), client_(std::move(client)) {}

QList<LibraryItem> LibraryRepository::visible() const {
    QList<LibraryItem> items;
    for (const LibraryItem& item : items_) {
        if (!item.removedAt.has_value()) {
            items.append(item);
        }
    }
    return items;
}

bool LibraryRepository::contains(const QString& id) const {
    return std::ranges::any_of(items_, [&id](const LibraryItem& item) {
        return item.id == id && !item.removedAt.has_value();
    });
}

QString LibraryRepository::itemId(const QString& type, const QString& metaId) {
    return type + u':' + metaId;
}

LibraryItem LibraryRepository::itemFromMeta(const QJsonObject& meta, qint64 nowMilliseconds) {
    const QString type = meta.value(u"type"_s).toString();
    LibraryItem item;
    item.id = itemId(type, meta.value(u"id"_s).toString());
    item.type = type;
    item.name = meta.value(u"name"_s).toString();
    if (meta.value(u"poster"_s).isString()) {
        item.poster = meta.value(u"poster"_s).toString();
    }
    item.addedAt = nowMilliseconds;
    item.updatedAt = nowMilliseconds;
    return item;
}

void LibraryRepository::adopt(QList<LibraryItem> items) {
    items_ = std::move(items);
    loaded_ = true;
    emit changed();
}

void LibraryRepository::refresh(Reply<std::monostate> reply) {
    Backend* const client = client_();
    if (client == nullptr) {
        failLater(this, reply, signedOut());
        return;
    }
    const quint64 generation = generation_;
    static_cast<void>(
        client->getLibrary([this, generation, reply](Result<QList<LibraryItem>> answer) {
            if (generation != generation_) {
                return;
            }
            if (!answer) {
                finish(reply, std::unexpected(std::move(answer.error())));
                return;
            }
            adopt(std::move(*answer));
            finish(reply, std::monostate{});
        }));
}

void LibraryRepository::upsert(const QList<LibraryItem>& items, Reply<std::monostate> reply) {
    Backend* const client = client_();
    if (client == nullptr) {
        failLater(this, reply, signedOut());
        return;
    }
    const quint64 generation = generation_;
    static_cast<void>(
        client->putLibrary(items, [this, generation, reply](Result<QList<LibraryItem>> answer) {
            if (generation != generation_) {
                return;
            }
            if (!answer) {
                finish(reply, std::unexpected(std::move(answer.error())));
                return;
            }
            adopt(std::move(*answer));
            finish(reply, std::monostate{});
        }));
}

void LibraryRepository::remove(const QString& id, qint64 nowMilliseconds,
                               Reply<std::monostate> reply) {
    const auto found = std::ranges::find_if(items_, [&id](const LibraryItem& item) {
        return item.id == id && !item.removedAt.has_value();
    });
    if (found == items_.end()) {
        if (reply) {
            QTimer::singleShot(0, this, [reply] { reply(std::monostate{}); });
        }
        return;
    }
    LibraryItem tombstone = *found;
    tombstone.removedAt = nowMilliseconds;
    tombstone.updatedAt = nowMilliseconds;
    upsert({tombstone}, std::move(reply));
}

void LibraryRepository::reset() {
    ++generation_;
    items_.clear();
    loaded_ = false;
    emit changed();
}

// ------------------------------------------------------------ Watch states

WatchStateRepository::WatchStateRepository(BackendSource client, PendingSource pending,
                                           QObject* parent)
    : QObject(parent), client_(std::move(client)), pending_(std::move(pending)) {}

QList<WatchState> WatchStateRepository::withPending(QList<WatchState> server,
                                                    const QList<WatchState>& pending) {
    for (const WatchState& state : pending) {
        const auto found = std::ranges::find(server, state.videoId, &WatchState::videoId);
        if (found == server.end()) {
            server.append(state);
        } else if (state.updatedAt > found->updatedAt) {
            *found = state;
        }
    }
    return server;
}

bool WatchStateRepository::rebuild() {
    QList<WatchState> view = pending_ ? withPending(server_, pending_()) : server_;
    if (view == states_) {
        return false;
    }
    states_ = std::move(view);
    return true;
}

void WatchStateRepository::showPending() {
    if (rebuild()) {
        emit changed();
    }
}

std::optional<WatchState> WatchStateRepository::forVideo(const QString& videoId) const {
    const auto found = std::ranges::find(states_, videoId, &WatchState::videoId);
    if (found == states_.end()) {
        return std::nullopt;
    }
    return *found;
}

void WatchStateRepository::adopt(QList<WatchState> states, quint64 askedAt) {
    if (askedAt != generation_) {
        return;
    }
    take(std::move(states));
}

void WatchStateRepository::take(QList<WatchState> states) {
    server_ = std::move(states);
    rebuild();
    loaded_ = true;
    emit changed();
}

void WatchStateRepository::refresh(Reply<std::monostate> reply) {
    Backend* const client = client_();
    if (client == nullptr) {
        failLater(this, reply, signedOut());
        return;
    }
    const quint64 generation = generation_;
    static_cast<void>(
        client->getWatchStates([this, generation, reply](Result<QList<WatchState>> answer) {
            if (generation != generation_) {
                return;
            }
            if (!answer) {
                // Unreachable (offline): what this device kept still shows.
                showPending();
                finish(reply, std::unexpected(std::move(answer.error())));
                return;
            }
            take(std::move(*answer));
            finish(reply, std::monostate{});
        }));
}

void WatchStateRepository::reset() {
    ++generation_;
    server_.clear();
    states_.clear();
    loaded_ = false;
    emit changed();
}

// ----------------------------------------------------------------- Add-ons

QSet<QString> hiddenGlobalCatalogs(const QJsonObject& settings) {
    QSet<QString> ids;
    for (const QJsonValue& value : settings.value(kHiddenGlobalCatalogsKey).toArray()) {
        if (value.isString()) {
            ids.insert(value.toString());
        }
    }
    return ids;
}

QJsonValue hiddenGlobalCatalogsWith(const QJsonObject& settings, const QString& addonId,
                                    bool hidden) {
    // In the order already saved, so a save changes no more than it must.
    QJsonArray ids;
    for (const QJsonValue& value : settings.value(kHiddenGlobalCatalogsKey).toArray()) {
        if (value.isString() && value.toString() != addonId) {
            ids.append(value);
        }
    }
    if (hidden) {
        ids.append(addonId);
    }
    return ids.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(ids);
}

AddonRepository::AddonRepository(BackendSource client, QObject* parent)
    : QObject(parent), client_(std::move(client)) {}

void AddonRepository::setTurnedOff(QSet<QString> ids) {
    if (ids == turnedOff_) {
        return;
    }
    turnedOff_ = std::move(ids);
    emit changed();
}

void AddonRepository::setHiddenGlobalCatalogs(QSet<QString> ids) {
    if (ids == hiddenGlobal_) {
        return;
    }
    hiddenGlobal_ = std::move(ids);
    emit changed();
}

QList<AddonEntry> AddonRepository::effective() const {
    QList<AddonEntry> addons;
    addons.reserve(addons_.global.size() + addons_.user.size());
    for (const AddonEntry& addon : addons_.global) {
        if (addons::isTurnedOff(addon.id, addon.manifest, turnedOff_)) {
            continue;
        }
        if (!hiddenGlobal_.contains(addon.id)) {
            addons.append(addon);
            continue;
        }
        // As the server sends an add-on hidden on its own entry: no catalogs.
        AddonEntry hidden = addon;
        hidden.manifest.insert(u"catalogs"_s, QJsonArray());
        addons.append(std::move(hidden));
    }
    for (const AddonEntry& addon : addons_.user) {
        if (!addon.providedGlobally && !addons::isTurnedOff(addon.id, addon.manifest, turnedOff_)) {
            addons.append(addon);
        }
    }
    return addons;
}

QList<AddonEntry> AddonRepository::featured() const {
    const auto isNotCinemeta = [](const AddonEntry& addon) {
        return addon.manifest.value(u"id"_s).toString() != u"com.linvo.cinemeta"_s;
    };
    QList<AddonEntry> inUse = effective();
    inUse.removeIf(isNotCinemeta);
    if (!inUse.isEmpty()) {
        return inUse;
    }
    QList<AddonEntry> provided = addons_.user;
    provided.removeIf(isNotCinemeta);
    return provided;
}

QList<BrowsableCatalog> browsableCatalogs(const QList<AddonEntry>& addons) {
    QList<BrowsableCatalog> catalogs;
    for (const AddonEntry& addon : addons) {
        const QString addonName = addon.manifest.value(u"name"_s).toString();
        for (const QJsonValue& value : addon.manifest.value(u"catalogs"_s).toArray()) {
            const QJsonObject catalog = value.toObject();
            if (!isHomeCatalogType(catalog.value(u"type"_s).toString())) {
                continue;
            }
            bool needsInput = !catalog.value(u"extraRequired"_s).toArray().isEmpty();
            for (const QJsonValue& extra : catalog.value(u"extra"_s).toArray()) {
                needsInput = needsInput || extra.toObject().value(u"isRequired"_s) == true;
            }
            if (!needsInput) {
                catalogs.append({addon.id, addonName, catalog});
            }
        }
    }
    return catalogs;
}

void AddonRepository::refresh(Reply<std::monostate> reply) {
    Backend* const client = client_();
    if (client == nullptr) {
        failLater(this, reply, signedOut());
        return;
    }
    const quint64 generation = generation_;
    static_cast<void>(client->getAddons([this, generation, reply](Result<AddonsResponse> answer) {
        if (generation != generation_) {
            return;
        }
        if (!answer) {
            finish(reply, std::unexpected(std::move(answer.error())));
            return;
        }
        addons_ = std::move(*answer);
        loaded_ = true;
        emit changed();
        finish(reply, std::monostate{});
    }));
}

void AddonRepository::setOwn(const QStringList& transportUrls, Reply<std::monostate> reply) {
    Backend* const client = client_();
    if (client == nullptr) {
        failLater(this, reply, signedOut());
        return;
    }
    const quint64 generation = generation_;
    static_cast<void>(client->putAddons(
        transportUrls, [this, generation, reply](Result<QList<AddonEntry>> answer) {
            if (generation != generation_) {
                return;
            }
            if (!answer) {
                finish(reply, std::unexpected(std::move(answer.error())));
                return;
            }
            // The answer lists the account's own add-ons only; the global ones stay.
            addons_.user = std::move(*answer);
            loaded_ = true;
            emit changed();
            finish(reply, std::monostate{});
        }));
}

void AddonRepository::reset() {
    ++generation_;
    addons_ = {};
    hiddenGlobal_.clear();
    turnedOff_.clear();
    loaded_ = false;
    emit changed();
}

// ------------------------------------------------------------ Capabilities

CapabilitiesRepository::CapabilitiesRepository(BackendSource client, QObject* parent)
    : QObject(parent), client_(std::move(client)) {}

void CapabilitiesRepository::refresh() {
    Backend* const client = client_();
    if (client == nullptr) {
        return;
    }
    const quint64 generation = generation_;
    static_cast<void>(client->getCapabilities([this, generation](Result<QJsonObject> answer) {
        if (generation != generation_ || !answer) {
            // A failure leaves everything off for now; the next refresh asks again.
            return;
        }
        capabilities_ = readCapabilities(*answer);
        loaded_ = true;
        emit changed();
    }));
}

void CapabilitiesRepository::reset() {
    ++generation_;
    capabilities_ = {};
    loaded_ = false;
    emit changed();
}

// -------------------------------------------------------------- Meta cache

MetaCache::MetaCache(BackendSource client, Clock now, QObject* parent)
    : QObject(parent),
      client_(std::move(client)),
      now_(now ? std::move(now) : Clock([] { return QDateTime::currentMSecsSinceEpoch(); })) {}

void MetaCache::get(const QString& type, const QString& id, Reply<QJsonObject> reply) {
    const QString key = type + u'\n' + id;
    if (const auto cached = entries_.constFind(key);
        cached != entries_.constEnd() && now_() - cached->at < kLifetimeMilliseconds) {
        QTimer::singleShot(0, this,
                           [reply = std::move(reply), meta = cached->meta] { reply(meta); });
        return;
    }
    // A request for this title is already on its way: share it.
    if (auto waiting = inFlight_.find(key); waiting != inFlight_.end()) {
        waiting->append(std::move(reply));
        return;
    }
    Backend* const client = client_();
    if (client == nullptr) {
        QTimer::singleShot(0, this, [reply = std::move(reply)] {
            reply(std::unexpected(Error{ErrorKind::Unauthorized, u"not signed in"_s}));
        });
        return;
    }
    inFlight_.insert(key, {std::move(reply)});
    const quint64 generation = generation_;
    static_cast<void>(
        client->getMeta(type, id, [this, key, generation](Result<QJsonObject> answer) {
            if (generation != generation_) {
                return;
            }
            const QList<Reply<QJsonObject>> waiting = inFlight_.take(key);
            if (answer) {
                if (!entries_.contains(key)) {
                    order_.push_back(key);
                }
                entries_.insert(key, {*answer, now_()});
                while (entries_.size() > kMaxEntries) {
                    entries_.remove(order_.front());
                    order_.pop_front();
                }
            }
            for (const Reply<QJsonObject>& waiter : waiting) {
                waiter(answer);
            }
        }));
}

void MetaCache::reset() {
    ++generation_;
    entries_.clear();
    order_.clear();
    // Everyone still waiting is told, so nothing waits for good on an answer
    // the generation will now drop.
    const auto waiting = std::exchange(inFlight_, {});
    QTimer::singleShot(0, this, [waiting] {
        for (const QList<Reply<QJsonObject>>& replies : waiting) {
            for (const Reply<QJsonObject>& reply : replies) {
                reply(std::unexpected(Error{ErrorKind::Cancelled, u"cancelled"_s}));
            }
        }
    });
}

}  // namespace halo::core
