#include "device/DeviceBackend.h"

#include "addons/ProvidedAddons.h"
#include "addons/TurnedOffAddons.h"
#include "api/Codec.h"
#include "async/CallGroup.h"
#include "device/DeviceRecords.h"
#include "rules/Ranking.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QTimer>
#include <QUuid>

#include <utility>

namespace halo::core::device {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

constexpr int kDocumentVersion = 1;

/// The error the server would answer, its body included.
Error apiError(int status, const QString& message) {
    const QByteArray body =
        QJsonDocument(QJsonObject{{u"error"_s, message}}).toJson(QJsonDocument::Compact);
    const ErrorKind kind = status == 401 ? ErrorKind::Unauthorized : ErrorKind::ServerStatus;
    return Error{kind, QString::fromUtf8(body), status};
}

QString collectionName(DeviceCollection collection) {
    switch (collection) {
    case DeviceCollection::Profile:
        return u"profile"_s;
    case DeviceCollection::Addons:
        return u"addons"_s;
    case DeviceCollection::Library:
        return u"library"_s;
    case DeviceCollection::WatchStates:
        return u"watch history"_s;
    case DeviceCollection::Settings:
        return u"settings"_s;
    }
    return u"data"_s;
}

/// A stored document exists but cannot be read back; it is left untouched.
Error dataError(DeviceCollection collection) {
    return Error{ErrorKind::Storage,
                 u"The %1 saved on this device could not be read."_s.arg(collectionName(collection))};
}

Error cancelled() {
    return Error{ErrorKind::Cancelled, u"cancelled"_s};
}

template <typename T>
Call answerLater(Reply<T> reply, Result<T> result) {
    return settleLater([reply = std::move(reply), result = std::move(result)]() mutable {
        reply(std::move(result));
    });
}

template <typename T>
Call failLater(Reply<T> reply, Error error) {
    return answerLater<T>(std::move(reply), std::unexpected(std::move(error)));
}

/// A collection's list field, or the error that it cannot be read. Missing
/// is an empty list.
Result<QJsonArray> readList(const DeviceStore& store, DeviceCollection collection,
                            const QString& field) {
    switch (store.state(collection)) {
    case DocumentState::Missing:
        return QJsonArray();
    case DocumentState::Unreadable:
        return std::unexpected(dataError(collection));
    case DocumentState::Present:
        break;
    }
    const QJsonObject document = store.document(collection).value_or(QJsonObject());
    if (document.value(u"version"_s).toInt(-1) != kDocumentVersion ||
        !document.value(field).isArray()) {
        return std::unexpected(dataError(collection));
    }
    return document.value(field).toArray();
}

QJsonObject listDocument(const QString& field, const QJsonArray& list) {
    return QJsonObject{{u"version"_s, kDocumentVersion}, {field, list}};
}

}  // namespace

DeviceBackend::DeviceBackend(Options options)
    : store_(options.store),
      resolver_({options.transport, options.timeoutMilliseconds, options.now}),
      now_(options.now ? std::move(options.now)
                       : std::function<qint64()>([] { return QDateTime::currentMSecsSinceEpoch(); })),
      newId_(options.newId ? std::move(options.newId) : std::function<QString()>([] {
          return QUuid::createUuid().toString(QUuid::WithoutBraces);
      })),
      tmdbCredential_(std::move(options.tmdbCredential)),
      onTmdbRefused_(std::move(options.onTmdbRefused)),
      transport_(std::move(options.transport)) {}

DeviceBackend::~DeviceBackend() {
    *alive_ = false;
}

// ----------------------------------------------------------------- Add-ons

Result<QList<DeviceBackend::StoredAddon>> DeviceBackend::readAddons() const {
    Result<QJsonArray> list = readList(*store_, DeviceCollection::Addons, u"addons"_s);
    if (!list) {
        return std::unexpected(std::move(list.error()));
    }
    QList<StoredAddon> addons;
    for (const QJsonValue& value : *list) {
        const QJsonObject entry = value.toObject();
        const QJsonValue id = entry.value(u"id"_s);
        const QJsonValue url = entry.value(u"transportUrl"_s);
        if (!id.isString() || !url.isString() || !entry.value(u"manifest"_s).isObject()) {
            return std::unexpected(dataError(DeviceCollection::Addons));
        }
        addons.append(StoredAddon{id.toString(), url.toString(),
                                  entry.value(u"manifest"_s).toObject(),
                                  entry.value(u"hideCatalogs"_s).toBool(false),
                                  static_cast<qint64>(entry.value(u"addedAt"_s).toDouble(0))});
    }
    return addons;
}

Result<std::monostate> DeviceBackend::writeAddons(const QList<StoredAddon>& addons) {
    QJsonArray list;
    for (const StoredAddon& addon : addons) {
        list.append(QJsonObject{{u"id"_s, addon.id},
                                {u"transportUrl"_s, addon.transportUrl},
                                {u"manifest"_s, addon.manifest},
                                {u"hideCatalogs"_s, addon.hideCatalogs},
                                {u"addedAt"_s, static_cast<double>(addon.addedAt)}});
    }
    return store_->write(DeviceCollection::Addons, listDocument(u"addons"_s, list));
}

Result<QList<addons::ResolvableAddon>> DeviceBackend::resolvable() const {
    Result<QList<StoredAddon>> stored = readAddons();
    if (!stored) {
        return std::unexpected(std::move(stored.error()));
    }
    const QSet<QString> off = turnedOffIds();
    const QHash<QString, QString> provided = providedIn(*stored, off);
    QList<addons::ResolvableAddon> list;
    for (const StoredAddon& addon : *stored) {
        if (!addons::isTurnedOff(addon.id, addon.manifest, off) && !provided.contains(addon.id)) {
            list.append({addon.id, addon.transportUrl, addon.manifest});
        }
    }
    return list;
}

QSet<QString> DeviceBackend::turnedOffIds() const {
    const Result<SettingsPayload> settings = storedSettings();
    return settings ? addons::disabledAddonIds(settings->value) : QSet<QString>();
}

QHash<QString, QString> DeviceBackend::providedIn(const QList<StoredAddon>& stored,
                                                  const QSet<QString>& off) {
    QList<addons::ProvidingCandidate> candidates;
    candidates.reserve(stored.size());
    for (const StoredAddon& addon : stored) {
        candidates.append({addon.id, addon.transportUrl, addon.manifest,
                           addons::isTurnedOff(addon.id, addon.manifest, off)});
    }
    return addons::providedAddons(candidates);
}

AddonEntry DeviceBackend::toEntry(const StoredAddon& addon, int position) {
    AddonEntry entry;
    entry.id = addon.id;
    entry.transportUrl = addon.transportUrl;
    entry.manifest = addon.manifest;
    // Hidden catalogs are stripped, as the server strips them.
    if (addon.hideCatalogs) {
        entry.manifest.insert(u"catalogs"_s, QJsonArray());
    }
    entry.position = position;
    entry.hideCatalogs = addon.hideCatalogs;
    return entry;
}

Result<QList<AddonEntry>> DeviceBackend::storedAddons() const {
    Result<QList<StoredAddon>> stored = readAddons();
    if (!stored) {
        return std::unexpected(std::move(stored.error()));
    }
    QList<AddonEntry> entries;
    for (const StoredAddon& addon : *stored) {
        AddonEntry entry;
        entry.id = addon.id;
        entry.transportUrl = addon.transportUrl;
        entry.manifest = addon.manifest;
        entry.position = static_cast<int>(entries.size());
        entry.hideCatalogs = addon.hideCatalogs;
        entries.append(entry);
    }
    return entries;
}

void DeviceBackend::exclusive(std::function<void(std::function<void()> done)> task) {
    addonQueue_.push_back(std::move(task));
    if (addonBusy_) {
        return;
    }
    addonBusy_ = true;
    // Started from the event loop, so a call never runs its task (and its
    // reply) inside itself.
    QTimer::singleShot(0, [this, alive = alive_] {
        if (*alive) {
            runNextAddonTask();
        }
    });
}

void DeviceBackend::runNextAddonTask() {
    if (addonQueue_.empty()) {
        addonBusy_ = false;
        return;
    }
    auto current = std::move(addonQueue_.front());
    addonQueue_.pop_front();
    auto finished = std::make_shared<bool>(false);
    current([this, alive = alive_, finished] {
        if (std::exchange(*finished, true)) {
            return;
        }
        QTimer::singleShot(0, [this, alive] {
            if (*alive) {
                runNextAddonTask();
            }
        });
    });
}

Call DeviceBackend::getAddons(Reply<AddonsResponse> reply) {
    Result<QList<StoredAddon>> stored = readAddons();
    if (!stored) {
        return failLater(std::move(reply), std::move(stored.error()));
    }
    // A copy another installed add-on provides is marked as the server marks
    // a personal copy of an add-on for everyone, so pages treat both alike.
    const QHash<QString, QString> provided = providedIn(*stored, turnedOffIds());
    QHash<QString, QString> names;
    for (const StoredAddon& addon : *stored) {
        names.insert(addon.id, addon.manifest.value(u"name"_s).toString());
    }
    AddonsResponse response;
    for (const StoredAddon& addon : *stored) {
        AddonEntry entry = toEntry(addon, static_cast<int>(response.user.size()));
        if (const auto by = provided.constFind(addon.id); by != provided.cend()) {
            entry.providedGlobally = true;
            entry.providedBy = names.value(*by);
        }
        response.user.append(std::move(entry));
    }
    return answerLater<AddonsResponse>(std::move(reply), std::move(response));
}

Call DeviceBackend::putAddons(const QStringList& transportUrls, Reply<QList<AddonEntry>> reply) {
    const QString problem = addonUrlsProblem(transportUrls);
    if (!problem.isEmpty()) {
        return failLater(std::move(reply), apiError(400, problem));
    }
    auto group = std::make_shared<CallGroup>();
    exclusive([this, alive = alive_, group, transportUrls,
               reply = std::move(reply)](std::function<void()> done) {
        if (group->cancelled()) {
            reply(std::unexpected(cancelled()));
            done();
            return;
        }
        Result<QList<StoredAddon>> stored = readAddons();
        if (!stored) {
            reply(std::unexpected(std::move(stored.error())));
            done();
            return;
        }
        QHash<QString, StoredAddon> current;
        for (const StoredAddon& addon : *stored) {
            current.insert(addon.transportUrl, addon);
        }
        QStringList added;
        for (const QString& url : transportUrls) {
            if (!current.contains(url)) {
                added.append(url);
            }
        }
        group->add(resolver_.fetchManifests(
            added, [this, alive, group, transportUrls, current, reply,
                    done](Result<QList<addons::ResolvedManifest>> fetched) {
                if (!*alive) {
                    return;
                }
                if (group->cancelled()) {
                    reply(std::unexpected(cancelled()));
                    done();
                    return;
                }
                if (!fetched) {
                    reply(std::unexpected(apiError(400, fetched.error().message)));
                    done();
                    return;
                }
                QHash<QString, QJsonObject> manifests;
                for (const addons::ResolvedManifest& entry : *fetched) {
                    manifests.insert(entry.transportUrl, entry.manifest);
                }
                const qint64 addedAt = now_();
                QList<StoredAddon> next;
                for (const QString& url : transportUrls) {
                    const auto kept = current.constFind(url);
                    next.append(kept != current.constEnd()
                                    ? *kept
                                    : StoredAddon{newId_(), url, manifests.value(url), false, addedAt});
                }
                const Result<std::monostate> written = writeAddons(next);
                if (!written) {
                    reply(std::unexpected(written.error()));
                    done();
                    return;
                }
                QList<AddonEntry> entries;
                for (const StoredAddon& addon : next) {
                    entries.append(toEntry(addon, static_cast<int>(entries.size())));
                }
                reply(std::move(entries));
                done();
            }));
    });
    return group;
}

Call DeviceBackend::patchAddon(const QString& addonId, bool hideCatalogs,
                               Reply<std::monostate> reply) {
    auto group = std::make_shared<CallGroup>();
    exclusive([this, group, addonId, hideCatalogs,
               reply = std::move(reply)](std::function<void()> done) {
        if (group->cancelled()) {
            reply(std::unexpected(cancelled()));
            done();
            return;
        }
        Result<QList<StoredAddon>> stored = readAddons();
        if (!stored) {
            reply(std::unexpected(std::move(stored.error())));
            done();
            return;
        }
        bool found = false;
        for (StoredAddon& addon : *stored) {
            if (addon.id == addonId) {
                addon.hideCatalogs = hideCatalogs;
                found = true;
            }
        }
        if (!found) {
            reply(std::unexpected(apiError(404, u"addon not found"_s)));
            done();
            return;
        }
        const Result<std::monostate> written = writeAddons(*stored);
        reply(written ? Result<std::monostate>(std::monostate{})
                      : Result<std::monostate>(std::unexpected(written.error())));
        done();
    });
    return group;
}

// -------------------------------------------------------------- Resolution

Call DeviceBackend::getCatalog(const QString& addonId, const QString& type, const QString& id,
                               const QMap<QString, QString>& extra, Reply<QJsonObject> reply) {
    if (addonId.isEmpty() || type.isEmpty() || id.isEmpty()) {
        return failLater(std::move(reply), apiError(400, u"addon, type and id are required"_s));
    }
    const QString problem = addons::AddonResolver::catalogExtraProblem(extra);
    if (!problem.isEmpty()) {
        return failLater(std::move(reply), apiError(400, problem));
    }
    // A copy another add-on provides still answers by id: its catalogs are no
    // longer listed, but a page holding an older list may still ask.
    Result<QList<StoredAddon>> installed = readAddons();
    if (!installed) {
        return failLater(std::move(reply), std::move(installed.error()));
    }
    const QSet<QString> off = turnedOffIds();
    for (const StoredAddon& addon : *installed) {
        if (addon.id != addonId || addons::isTurnedOff(addon.id, addon.manifest, off)) {
            continue;
        }
        return resolver_.fetchCatalog(
            {addon.id, addon.transportUrl, addon.manifest}, type, id, extra,
            [reply = std::move(reply)](Result<QJsonObject> answer) {
                if (answer) {
                    reply(std::move(answer));
                    return;
                }
                if (answer.error().kind == ErrorKind::Cancelled) {
                    reply(std::unexpected(answer.error()));
                    return;
                }
                // Here the add-on is the server being asked, so its "slow
                // down" is passed on as it is: Search gives a catalog that
                // said so no second try at once.
                if (answer.error().kind == ErrorKind::ServerStatus && answer.error().status == 429) {
                    reply(std::unexpected(apiError(429, u"addon rate limited"_s)));
                    return;
                }
                reply(std::unexpected(apiError(502, u"catalog fetch failed"_s)));
            });
    }
    return failLater(std::move(reply), apiError(403, u"addon not installed"_s));
}

Call DeviceBackend::getMeta(const QString& type, const QString& id, Reply<QJsonObject> reply) {
    if (type.isEmpty() || id.isEmpty()) {
        return failLater(std::move(reply), apiError(400, u"type and id are required"_s));
    }
    Result<QList<addons::ResolvableAddon>> installed = resolvable();
    if (!installed) {
        return failLater(std::move(reply), std::move(installed.error()));
    }
    return resolver_.resolveMetaWithCast(
        *installed, type, id, [reply = std::move(reply)](Result<std::optional<QJsonObject>> meta) {
            if (!meta) {
                reply(std::unexpected(std::move(meta.error())));
                return;
            }
            if (!meta->has_value()) {
                reply(std::unexpected(apiError(404, u"no metadata found"_s)));
                return;
            }
            reply(std::move(**meta));
        });
}

Call DeviceBackend::getStreams(const QString& type, const QString& videoId,
                               const StreamRankingInput& ranking, Reply<QJsonObject> reply) {
    if (type.isEmpty() || videoId.isEmpty()) {
        return failLater(std::move(reply), apiError(400, u"type and videoId are required"_s));
    }
    Result<QList<addons::ResolvableAddon>> installed = resolvable();
    if (!installed) {
        return failLater(std::move(reply), std::move(installed.error()));
    }
    const StreamRankingInput input = normalizeRankingInput(ranking);
    return resolver_.resolveStreams(
        *installed, type, videoId, [input, reply = std::move(reply)](Result<QJsonObject> result) {
            if (!result) {
                reply(std::move(result));
                return;
            }
            // Ranked by the same rule, and the same function, as the API's answer.
            reply(rankStreamResults(std::move(*result), input));
        });
}

Call DeviceBackend::getNextEpisode(const NextEpisodeQuery& query, Reply<QJsonObject> reply) {
    if (query.type.isEmpty() || query.metaId.isEmpty() || query.videoId.isEmpty()) {
        return failLater(std::move(reply),
                         apiError(400, u"type, metaId and videoId are required"_s));
    }
    if (query.bingeGroup.size() > addons::AddonResolver::kMaxBingeGroupLength) {
        return failLater(std::move(reply), apiError(400, u"bingeGroup too long"_s));
    }
    Result<QList<addons::ResolvableAddon>> installed = resolvable();
    if (!installed) {
        return failLater(std::move(reply), std::move(installed.error()));
    }
    return resolver_.resolveNextEpisode(
        *installed, query, [reply = std::move(reply)](Result<std::optional<QJsonObject>> next) {
            if (!next) {
                reply(std::unexpected(std::move(next.error())));
                return;
            }
            if (!next->has_value()) {
                reply(std::unexpected(apiError(404, u"no metadata found"_s)));
                return;
            }
            reply(std::move(**next));
        });
}

Call DeviceBackend::getSubtitles(const QString& type, const QString& videoId,
                                 const SubtitleQuery& query, Reply<QJsonObject> reply) {
    if (type.isEmpty() || videoId.isEmpty()) {
        return failLater(std::move(reply), apiError(400, u"type and videoId are required"_s));
    }
    const QString problem = addons::AddonResolver::subtitleQueryProblem(query);
    if (!problem.isEmpty()) {
        return failLater(std::move(reply), apiError(400, problem));
    }
    Result<QList<addons::ResolvableAddon>> installed = resolvable();
    if (!installed) {
        return failLater(std::move(reply), std::move(installed.error()));
    }
    return resolver_.resolveSubtitles(*installed, type, videoId, query, std::move(reply));
}

// --------------------------------------------- Library, history, settings

Result<QList<LibraryItem>> DeviceBackend::storedLibrary() const {
    Result<QJsonArray> list = readList(*store_, DeviceCollection::Library, u"items"_s);
    if (!list) {
        return std::unexpected(std::move(list.error()));
    }
    Result<QList<LibraryItem>> items = readLibrary(*list);
    if (!items) {
        return std::unexpected(dataError(DeviceCollection::Library));
    }
    return items;
}

Result<QList<WatchState>> DeviceBackend::storedWatchStates() const {
    Result<QJsonArray> list = readList(*store_, DeviceCollection::WatchStates, u"states"_s);
    if (!list) {
        return std::unexpected(std::move(list.error()));
    }
    Result<QList<WatchState>> states = readWatchStates(*list);
    if (!states) {
        return std::unexpected(dataError(DeviceCollection::WatchStates));
    }
    return states;
}

Result<SettingsPayload> DeviceBackend::storedSettings() const {
    switch (store_->state(DeviceCollection::Settings)) {
    case DocumentState::Missing:
        return SettingsPayload{};
    case DocumentState::Unreadable:
        return std::unexpected(dataError(DeviceCollection::Settings));
    case DocumentState::Present:
        break;
    }
    const QJsonObject document =
        store_->document(DeviceCollection::Settings).value_or(QJsonObject());
    if (document.value(u"version"_s).toInt(-1) != kDocumentVersion ||
        !document.value(u"value"_s).isObject() || !document.value(u"updatedAt"_s).isDouble()) {
        return std::unexpected(dataError(DeviceCollection::Settings));
    }
    return SettingsPayload{document.value(u"value"_s).toObject(),
                           static_cast<qint64>(document.value(u"updatedAt"_s).toDouble())};
}

Call DeviceBackend::getLibrary(Reply<QList<LibraryItem>> reply) {
    // Everything stored, tombstones included, as the server answers.
    return answerLater(std::move(reply), storedLibrary());
}

Call DeviceBackend::putLibrary(const QList<LibraryItem>& items, Reply<QList<LibraryItem>> reply) {
    for (const LibraryItem& item : items) {
        const QString problem = libraryItemProblem(item);
        if (!problem.isEmpty()) {
            return failLater(std::move(reply), apiError(400, problem));
        }
    }
    Result<QList<LibraryItem>> stored = storedLibrary();
    if (!stored) {
        return failLater(std::move(reply), std::move(stored.error()));
    }
    QList<LibraryItem> merged = mergeLibrary(*stored, items);
    QJsonArray list;
    for (const LibraryItem& item : merged) {
        list.append(writeLibraryItem(item));
    }
    const Result<std::monostate> written =
        store_->write(DeviceCollection::Library, listDocument(u"items"_s, list));
    if (!written) {
        return failLater(std::move(reply), written.error());
    }
    return answerLater<QList<LibraryItem>>(std::move(reply), std::move(merged));
}

Call DeviceBackend::getWatchStates(Reply<QList<WatchState>> reply) {
    // Removed rows stay stored, so the removal outlasts stale copies, but
    // are never returned, as on the server.
    Result<QList<WatchState>> stored = storedWatchStates();
    if (!stored) {
        return failLater(std::move(reply), std::move(stored.error()));
    }
    return answerLater<QList<WatchState>>(std::move(reply), liveWatchStates(*stored));
}

Call DeviceBackend::putWatchStates(const QList<WatchState>& states,
                                   Reply<QList<WatchState>> reply) {
    for (const WatchState& state : states) {
        const QString problem = watchStateProblem(state);
        if (!problem.isEmpty()) {
            return failLater(std::move(reply), apiError(400, problem));
        }
    }
    Result<QList<WatchState>> stored = storedWatchStates();
    if (!stored) {
        return failLater(std::move(reply), std::move(stored.error()));
    }
    const QList<WatchState> merged = mergeWatchStates(*stored, states);
    QJsonArray list;
    for (const WatchState& state : merged) {
        list.append(writeWatchState(state));
    }
    const Result<std::monostate> written =
        store_->write(DeviceCollection::WatchStates, listDocument(u"states"_s, list));
    if (!written) {
        return failLater(std::move(reply), written.error());
    }
    return answerLater<QList<WatchState>>(std::move(reply), liveWatchStates(merged));
}

Call DeviceBackend::getSettings(Reply<SettingsPayload> reply) {
    return answerLater(std::move(reply), storedSettings());
}

Call DeviceBackend::putSettings(const QJsonObject& value, qint64 updatedAt,
                                Reply<SettingsPayload> reply) {
    const QString problem = settingsProblem(value, updatedAt);
    if (!problem.isEmpty()) {
        return failLater(std::move(reply), apiError(400, problem));
    }
    Result<SettingsPayload> stored = storedSettings();
    if (!stored) {
        return failLater(std::move(reply), std::move(stored.error()));
    }
    // Kept only when strictly newer than what is there; the answer is
    // whatever is kept afterwards.
    if (stored->updatedAt > 0 && updatedAt <= stored->updatedAt) {
        return answerLater(std::move(reply), std::move(stored));
    }
    const Result<std::monostate> written = store_->write(
        DeviceCollection::Settings, QJsonObject{{u"version"_s, kDocumentVersion},
                                                {u"value"_s, value},
                                                {u"updatedAt"_s, static_cast<double>(updatedAt)}});
    if (!written) {
        return failLater(std::move(reply), written.error());
    }
    return answerLater<SettingsPayload>(std::move(reply), SettingsPayload{value, updatedAt});
}

// ------------------------------------------------------ People and lookups

const people::TmdbClient* DeviceBackend::tmdbClient() {
    const std::optional<people::TmdbCredential> credential =
        tmdbCredential_ ? tmdbCredential_() : std::nullopt;
    if (!credential.has_value() || credential->value == refusedKey_) {
        return nullptr;
    }
    if (!tmdb_.has_value() || tmdb_->first != credential->value) {
        people::TmdbClient client({*credential, transport_, now_,
                                   [this, alive = alive_, refused = *credential] {
                                       if (!*alive) {
                                           return;
                                       }
                                       refusedKey_ = refused.value;
                                       if (onTmdbRefused_) {
                                           onTmdbRefused_(refused);
                                       }
                                   }});
        tmdb_.emplace(credential->value, std::move(client));
    }
    return &tmdb_->second;
}

Call DeviceBackend::peopleCall(
    const std::function<void(const people::TmdbClient&, people::AnswerReply)>& answer,
    Reply<QJsonObject> reply) {
    const people::TmdbClient* client = tmdbClient();
    if (client == nullptr) {
        return failLater(std::move(reply), apiError(404, u"not_available"_s));
    }
    auto group = std::make_shared<CallGroup>();
    answer(*client, [group, reply = std::move(reply)](people::RouteAnswer result) {
        if (group->cancelled()) {
            reply(std::unexpected(cancelled()));
            return;
        }
        if (result.status == 200) {
            reply(std::move(result.body));
            return;
        }
        const QJsonValue message = result.body.value(u"error"_s);
        reply(std::unexpected(
            apiError(result.status, message.isString() ? message.toString() : u"lookup failed"_s)));
    });
    return group;
}

/// People search and id lookups work while a key is saved that TMDB has not
/// refused; magnets need an account's debrid service.
Call DeviceBackend::getCapabilities(Reply<QJsonObject> reply) {
    const bool usable = tmdbClient() != nullptr;
    return answerLater<QJsonObject>(std::move(reply), QJsonObject{{u"people"_s, usable},
                                                                  {u"lookup"_s, usable},
                                                                  {u"magnets"_s, false},
                                                                  {u"magnetsCachedOnly"_s, true}});
}

Call DeviceBackend::searchPeople(const QString& query, Reply<QJsonObject> reply) {
    return peopleCall(
        [query](const people::TmdbClient& client, people::AnswerReply done) {
            people::peopleSearchAnswer(client, query, std::move(done));
        },
        std::move(reply));
}

Call DeviceBackend::getPerson(qint64 tmdbId, Reply<QJsonObject> reply) {
    return peopleCall(
        [tmdbId](const people::TmdbClient& client, people::AnswerReply done) {
            people::personAnswer(client, QString::number(tmdbId), std::move(done));
        },
        std::move(reply));
}

Call DeviceBackend::lookup(const QString& source, const QString& id, Reply<QJsonObject> reply) {
    return peopleCall(
        [source, id](const people::TmdbClient& client, people::AnswerReply done) {
            people::lookupAnswer(client, source, id, std::move(done));
        },
        std::move(reply));
}

}  // namespace halo::core::device
