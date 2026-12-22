#pragma once

#include "api/Backend.h"
#include "api/PlaybackRules.h"
#include "api/TokenProvider.h"
#include "api/Types.h"
#include "async/Reply.h"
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

/// Which of the account's add-ons a resolution request has the server ask.
/// `Global`: only the add-ons for everyone (`ownAddons=device`), because the
/// app asks the account's own add-ons itself, from this device; only a
/// server whose capabilities name `ownAddonsOnDevice` honours it.
enum class ServerAddons { All, Global };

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
class HaloClient final : public Backend {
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

    /// Whether the server says it is healthy (`GET /health`, `{ok: true}`).
    Call getHealth(Reply<bool> reply);

    // Account.
    Call getAuthConfig(Reply<AuthConfig> reply);
    Call getMe(Reply<Me> reply);
    /// The profile picture, or nothing when the account has none.
    Call getAvatar(Reply<std::optional<QByteArray>> reply);

    // Add-ons.
    Call getAddons(Reply<AddonsResponse> reply) override;
    /// Declares the caller's own list; the array's order is the priority.
    /// The server fetches and validates each manifest itself.
    Call putAddons(const QStringList& transportUrls, Reply<QList<AddonEntry>> reply) override;
    Call patchAddon(const QString& addonId, bool hideCatalogs, Reply<std::monostate> reply) override;

    // Resolution, through the server's own add-on set.
    Call getCatalog(const QString& addonId, const QString& type, const QString& id,
                    const QMap<QString, QString>& extra, Reply<QJsonObject> reply) override;
    Call getMeta(const QString& type, const QString& id, Reply<QJsonObject> reply) override;
    Call getStreams(const QString& type, const QString& videoId, const StreamRankingInput& ranking,
                    Reply<QJsonObject> reply) override;
    Call getNextEpisode(const NextEpisodeQuery& query, Reply<QJsonObject> reply) override;
    Call getSubtitles(const QString& type, const QString& videoId, const SubtitleQuery& query,
                      Reply<QJsonObject> reply) override;
    /// The same requests, asking the server for `addons` only.
    Call getMeta(ServerAddons addons, const QString& type, const QString& id,
                 Reply<QJsonObject> reply);
    Call getStreams(ServerAddons addons, const QString& type, const QString& videoId,
                    const StreamRankingInput& ranking, Reply<QJsonObject> reply);
    Call getNextEpisode(ServerAddons addons, const NextEpisodeQuery& query,
                        Reply<QJsonObject> reply);
    Call getSubtitles(ServerAddons addons, const QString& type, const QString& videoId,
                      const SubtitleQuery& query, Reply<QJsonObject> reply);

    // Synced data.
    Call getLibrary(Reply<QList<LibraryItem>> reply) override;
    Call putLibrary(const QList<LibraryItem>& items, Reply<QList<LibraryItem>> reply) override;
    Call getWatchStates(Reply<QList<WatchState>> reply) override;
    Call putWatchStates(const QList<WatchState>& states, Reply<QList<WatchState>> reply) override;
    Call getSettings(Reply<SettingsPayload> reply) override;
    Call putSettings(const QJsonObject& value, qint64 updatedAt, Reply<SettingsPayload> reply) override;

    // What this server offers beyond the shared contract: a server without
    // the route (404) offers none of it, which is a definitive answer.
    Call getCapabilities(Reply<QJsonObject> reply) override;
    Call searchPeople(const QString& query, Reply<QJsonObject> reply) override;
    Call getPerson(qint64 tmdbId, Reply<QJsonObject> reply) override;
    /// `source` is `imdb` or `tvdb`.
    Call lookup(const QString& source, const QString& id, Reply<QJsonObject> reply) override;
    Call addMagnet(const QString& infoHash, const QString& name, Reply<QJsonObject> reply);
    Call getMagnet(const QString& id, Reply<QJsonObject> reply);
    Call forgetMagnet(const QString& id, Reply<std::monostate> reply);

    // Rules about playing through the server's own sources (servers whose
    // capabilities say `playbackRules`).
    /// The counter, and whether `videoId` can play; an empty id asks for the
    /// counter alone.
    Call getAllowance(const QString& videoId, Reply<Allowance> reply);
    /// Asks before a link plays, and says how playback goes on.
    Call reportPlayback(const PlaybackReport& report, Reply<PlaybackVerdict> reply);

    /// The URL that fetches `target` through the API's proxy.
    [[nodiscard]] QString proxyUrl(const QString& target) const;

private:
    std::shared_ptr<detail::ClientShared> shared_;
};

}  // namespace halo::core
