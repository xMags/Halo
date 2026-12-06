#pragma once

#include "api/Types.h"
#include "async/Reply.h"

#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

#include <optional>
#include <variant>

namespace halo::core {

/// A video's own details, for the subtitle search.
struct SubtitleQuery {
    QString videoHash;
    std::optional<qint64> videoSize;
    QString filename;
};

/// Where an episode's follower is asked for.
struct NextEpisodeQuery {
    QString type;
    QString metaId;
    QString videoId;
    QString addonId;
    QString bingeGroup;
};

/// Everything the app's pages ask of a backend. `HaloClient` answers it from
/// the account on the Halo server; `DeviceBackend` answers it on this PC for
/// someone using Halo without an account, with the statuses the server would
/// answer, so callers handle both alike. Account-only calls (the account,
/// global add-ons, magnets) stay on `HaloClient`.
///
/// The same calls as `HaloBackend` in `packages/core/src/api/backend.ts`.
/// GUI thread only.
class Backend {
public:
    Backend() = default;
    Backend(const Backend&) = delete;
    Backend& operator=(const Backend&) = delete;
    virtual ~Backend() = default;

    // Add-ons.
    virtual Call getAddons(Reply<AddonsResponse> reply) = 0;
    /// Declares the caller's own list; the array's order is the priority.
    /// Each new manifest is fetched and validated, all or nothing.
    virtual Call putAddons(const QStringList& transportUrls, Reply<QList<AddonEntry>> reply) = 0;
    virtual Call patchAddon(const QString& addonId, bool hideCatalogs,
                            Reply<std::monostate> reply) = 0;

    // Resolution, through the installed add-ons.
    virtual Call getCatalog(const QString& addonId, const QString& type, const QString& id,
                            const QMap<QString, QString>& extra, Reply<QJsonObject> reply) = 0;
    virtual Call getMeta(const QString& type, const QString& id, Reply<QJsonObject> reply) = 0;
    virtual Call getStreams(const QString& type, const QString& videoId,
                            const StreamRankingInput& ranking, Reply<QJsonObject> reply) = 0;
    virtual Call getNextEpisode(const NextEpisodeQuery& query, Reply<QJsonObject> reply) = 0;
    virtual Call getSubtitles(const QString& type, const QString& videoId,
                              const SubtitleQuery& query, Reply<QJsonObject> reply) = 0;

    // Synced data.
    virtual Call getLibrary(Reply<QList<LibraryItem>> reply) = 0;
    virtual Call putLibrary(const QList<LibraryItem>& items, Reply<QList<LibraryItem>> reply) = 0;
    virtual Call getWatchStates(Reply<QList<WatchState>> reply) = 0;
    virtual Call putWatchStates(const QList<WatchState>& states,
                                Reply<QList<WatchState>> reply) = 0;
    virtual Call getSettings(Reply<SettingsPayload> reply) = 0;
    virtual Call putSettings(const QJsonObject& value, qint64 updatedAt,
                             Reply<SettingsPayload> reply) = 0;

    // What this backend offers beyond the shared contract.
    virtual Call getCapabilities(Reply<QJsonObject> reply) = 0;
    virtual Call searchPeople(const QString& query, Reply<QJsonObject> reply) = 0;
    virtual Call getPerson(qint64 tmdbId, Reply<QJsonObject> reply) = 0;
    /// `source` is `imdb` or `tvdb`.
    virtual Call lookup(const QString& source, const QString& id, Reply<QJsonObject> reply) = 0;
};

}  // namespace halo::core
