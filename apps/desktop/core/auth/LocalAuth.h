#pragma once

#include "api/TokenProvider.h"
#include "api/Types.h"
#include "async/Reply.h"
#include "net/HttpTransport.h"
#include "secrets/SecretStore.h"

#include <QString>

#include <functional>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

namespace halo::core {

/// The session of a local-accounts server: the server itself issues the
/// token, and a refresh posts back to it.
///
/// Tokens live 30 days. Using the app inside the last 15 renews the token,
/// so an active device stays signed in until the server's absolute cap; a
/// token about to expire (inside a minute) must be renewed before it is
/// used. Only a 401 from the refresh endpoint ends a session, as the server
/// has then dropped it for good (the user was deleted, or the cap passed); a
/// network failure never signs anyone out.
///
/// The session is kept in the `SecretStore`. GUI thread only.
class LocalAuth final : public TokenProvider {
public:
    struct Session {
        /// The server that issued the token. It need not be the built-in
        /// one: a person may sign in to a server of their own.
        QString serverUrl;
        QString token;
        /// Epoch milliseconds.
        qint64 expiresAt = 0;
        /// An opaque local partition for the downloads of this session;
        /// not an auth claim.
        QString downloadOwner;
    };

    /// Renewed this long before the nominal expiry, so a request in flight
    /// does not race it.
    static constexpr qint64 kExpiryMarginMilliseconds = 60'000;
    /// Inside this window the token is renewed on use.
    static constexpr qint64 kProactiveRefreshMilliseconds = 15LL * 86'400'000;

    using Clock = std::function<qint64()>;

    LocalAuth(std::shared_ptr<HttpTransport> transport, std::shared_ptr<SecretStore> store,
              Clock now = nullptr);

    /// Loads the saved session. Answers whether there was one.
    void restore(Reply<bool> reply);

    /// Signs in with a username and password. On failure the error's
    /// `status` is the server's (401 wrong credentials, 429 too many
    /// attempts) or 0 when it never answered.
    void signIn(const QString& serverUrl, const QString& username, const QString& password,
                Reply<std::monostate> reply);

    /// Forgets the session on this device. Tokens are stateless, so there
    /// is nothing to revoke: the server's kill switch is deleting the user.
    void signOut(Reply<std::monostate> reply);

    [[nodiscard]] const std::optional<Session>& session() const noexcept { return session_; }
    void setDownloadOwner(const QString& downloadOwner);

    void accessToken(TokenCallback callback) override;
    void refresh(TokenCallback callback) override;

private:
    void persist();
    void startRefresh();
    void finishRefresh(Result<std::optional<QString>> answer);
    /// The saved session changed or ended: a refresh still in flight was asked
    /// for the old one, so its waiters get `Cancelled` (never the next
    /// session's token) and the next refresh starts a request of its own.
    void endSessionRefresh();
    /// Posts `body` to `path` on `serverUrl` and reads a session token.
    void postToken(const QString& serverUrl, const QString& path, const QByteArray& body,
                   const std::optional<QString>& bearer, Reply<LocalSessionToken> reply);

    std::shared_ptr<HttpTransport> transport_;
    std::shared_ptr<SecretStore> store_;
    Clock now_;
    std::optional<Session> session_;
    bool refreshing_ = false;
    std::vector<TokenCallback> waiting_;
    /// Bumped whenever the saved session changes hands, so an answer for a
    /// session that has since ended is ignored.
    quint64 generation_ = 0;
};

}  // namespace halo::core
