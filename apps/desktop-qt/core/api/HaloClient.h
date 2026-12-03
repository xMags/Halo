#pragma once

#include "api/TokenProvider.h"
#include "api/Types.h"
#include "error/Error.h"
#include "net/HttpTransport.h"

#include <QByteArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>
#include <optional>
#include <variant>

namespace halo::core {

namespace detail {
struct ClientShared;
}

/// How a call reports back: once, on the calling thread, from the event
/// loop. A cancelled call reports `ErrorKind::Cancelled`.
template <typename T>
using Reply = std::function<void(Result<T>)>;

/// A request in flight; `cancel` calls it off.
using Call = std::shared_ptr<HttpCall>;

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

/// Typed client for the Halo API: every endpoint the apps use.
///
/// Every request carries the provider's bearer token. A 401 asks the
/// provider to refresh once and retries once; a refresh the server rejected
/// (the provider answers with no token) calls `onUnauthorized`, and a 401
/// that survives a successful refresh only fails that request, because the
/// server can briefly refuse a token the identity provider has just issued.
/// A request that could not be sent never signs anyone out.
///
/// Add-on payloads (catalogs, metas, streams, subtitles) stay JSON: the
/// rules in `rules/` read them. GUI thread only.
class HaloClient {
public:
    struct Options {
        /// The server, without a trailing slash.
        QString baseUrl;
        std::shared_ptr<HttpTransport> transport;
        /// Null: requests go out unauthenticated and a 401 is final.
        std::shared_ptr<TokenProvider> tokens;
        /// The session is definitively over; the app should sign out.
        std::function<void()> onUnauthorized;
    };

    explicit HaloClient(Options options);

    [[nodiscard]] const QString& baseUrl() const noexcept;

    // Account.
    Call getAuthConfig(Reply<AuthConfig> reply);
    Call getMe(Reply<Me> reply);
    /// The profile picture, or nothing when the account has none.
    Call getAvatar(Reply<std::optional<QByteArray>> reply);

    // Add-ons.
    Call getAddons(Reply<AddonsResponse> reply);
    /// Declares the caller's own list; the array's order is the priority.
    /// The server fetches and validates each manifest itself.
    Call putAddons(const QStringList& transportUrls, Reply<QList<AddonEntry>> reply);
    Call putGlobalAddons(const QStringList& transportUrls, Reply<QList<AddonEntry>> reply);
    Call patchAddon(const QString& addonId, bool hideCatalogs, Reply<std::monostate> reply);
    Call patchGlobalAddon(const QString& addonId, bool hideCatalogs, Reply<std::monostate> reply);

    // Resolution, through the server's own add-on set.
    Call getCatalog(const QString& addonId, const QString& type, const QString& id,
                    const QMap<QString, QString>& extra, Reply<QJsonObject> reply);
    Call getMeta(const QString& type, const QString& id, Reply<QJsonObject> reply);
    Call getStreams(const QString& type, const QString& videoId, const StreamRankingInput& ranking,
                    Reply<QJsonObject> reply);
    Call getNextEpisode(const NextEpisodeQuery& query, Reply<QJsonObject> reply);
    Call getSubtitles(const QString& type, const QString& videoId, const SubtitleQuery& query,
                      Reply<QJsonObject> reply);

    // Synced data.
    Call getLibrary(Reply<QList<LibraryItem>> reply);
    Call putLibrary(const QList<LibraryItem>& items, Reply<QList<LibraryItem>> reply);
    Call getWatchStates(Reply<QList<WatchState>> reply);
    Call putWatchStates(const QList<WatchState>& states, Reply<QList<WatchState>> reply);
    Call getSettings(Reply<SettingsPayload> reply);
    Call putSettings(const QJsonObject& value, qint64 updatedAt, Reply<SettingsPayload> reply);

    // What this server offers beyond the shared contract: a server without
    // the route (404) offers none of it, which is a definitive answer.
    Call getCapabilities(Reply<QJsonObject> reply);
    Call searchPeople(const QString& query, Reply<QJsonObject> reply);
    Call getPerson(qint64 tmdbId, Reply<QJsonObject> reply);
    /// `source` is `imdb` or `tvdb`.
    Call lookup(const QString& source, const QString& id, Reply<QJsonObject> reply);
    Call addMagnet(const QString& infoHash, const QString& name, Reply<QJsonObject> reply);
    Call getMagnet(const QString& id, Reply<QJsonObject> reply);
    Call forgetMagnet(const QString& id, Reply<std::monostate> reply);

    /// The URL that fetches `target` through the API's proxy.
    [[nodiscard]] QString proxyUrl(const QString& target) const;

private:
    std::shared_ptr<detail::ClientShared> shared_;
};

}  // namespace halo::core
