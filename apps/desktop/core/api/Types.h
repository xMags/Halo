#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace halo::core {

/// DTOs shared between the Halo API and the apps. Timestamps are Unix
/// milliseconds. The shapes follow `packages/core/src/api/types.ts`.

/// The authenticated user as `GET /auth/me` returns it.
struct Me {
    QString id;
    QString username;
    /// Computed by the server per request; never derived from a token.
    bool isAdmin = false;
    qint64 createdAt = 0;
    /// The account's tier, from a server that has tiers.
    std::optional<QString> plan;
    /// Fingerprint of the profile picture; it changes exactly when the
    /// picture does, so the image is cached by it.
    std::optional<QString> avatarVersion;
};

struct LibraryItem {
    /// `<type>:<metaId>`, such as `movie:tt0111161`.
    QString id;
    QString type;
    QString name;
    std::optional<QString> poster;
    qint64 addedAt = 0;
    /// A removal is a tombstone, so it syncs instead of being resurrected.
    std::optional<qint64> removedAt;
    /// Set by the client; the server keeps the newest write.
    qint64 updatedAt = 0;
};

struct WatchState {
    /// The meta id for a movie, the video id (`tt0944947:1:2`) for an episode.
    QString videoId;
    /// The library item this video belongs to.
    QString itemId;
    double positionSec = 0.0;
    double durationSec = 0.0;
    bool watched = false;
    std::optional<QString> name;
    std::optional<QString> poster;
    /// Set when the video was removed from the history: the row is a
    /// tombstone that forgets its progress.
    std::optional<qint64> removedAt;
    qint64 updatedAt = 0;

    bool operator==(const WatchState&) const = default;
};

/// The synced preferences. Fields the app does not know are kept and sent
/// back as they came, so another client's settings survive.
struct SettingsPayload {
    QJsonObject value;
    qint64 updatedAt = 0;
};

/// One add-on, as the server lists it. The manifest is the add-on's own, so
/// it stays JSON until a rule reads it.
struct AddonEntry {
    /// Opaque and server-assigned; resolution endpoints are addressed by it.
    QString id;
    /// Absent on a global entry for a non-admin: transport URLs can embed
    /// secrets, so only the opaque id leaves the server.
    std::optional<QString> transportUrl;
    QJsonObject manifest;
    int position = 0;
    bool hideCatalogs = false;
    /// A personal copy of what the admin installs for everyone.
    bool providedGlobally = false;
    /// Without an account: the name of the installed add-on that provides
    /// this one (set with `providedGlobally`), for display. Empty otherwise.
    QString providedBy;
};

struct AddonsResponse {
    QList<AddonEntry> global;
    QList<AddonEntry> user;
};

/// How the server at `/auth/config` says it authenticates.
struct AuthConfig {
    /// `oidc`, `local`, or a mode only a sign-in add-on knows.
    QString mode;
    /// OIDC only.
    QString issuer;
    QString clientId;
    QStringList scopes;
    /// Local only: a TV can sign in with a code approved on a phone.
    bool deviceSignIn = false;
    /// The whole answer. For a mode this app does not know, its fields are
    /// whatever the server sent and untrusted until the add-on has read them.
    QJsonObject raw;
};

/// A token a local-mode server issues (login and refresh both return one).
struct LocalSessionToken {
    QString token;
    /// Epoch milliseconds; the sliding refresh is scheduled off it.
    qint64 expiresAt = 0;
};

/// What the line and title look like, for ranking streams. Zero means
/// unknown, and an unknown value is left out of the request.
struct StreamRankingInput {
    double lineMbps = 0.0;
    int runtimeSeconds = 0;
};

}  // namespace halo::core
