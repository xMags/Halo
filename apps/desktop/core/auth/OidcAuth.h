#pragma once

#include "api/TokenProvider.h"
#include "api/Types.h"
#include "async/Reply.h"
#include "auth/SignInFailure.h"
#include "auth/UrlOpener.h"
#include "net/HttpTransport.h"
#include "secrets/SecretStore.h"

#include <QString>

#include <functional>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

namespace halo::core {

/// The session of an OIDC deployment: the app signs in to the identity
/// provider the Halo server names, in the system browser (RFC 8252) with
/// PKCE, and keeps rotating refresh tokens.
///
/// Token and revocation requests are plain form posts: nothing may rewrite
/// the endpoint URLs the provider's discovery document names (Authentik's
/// trailing slashes are load-bearing). Only `invalid_grant` from a refresh
/// ends a session; a network failure never does. The session is kept in the
/// `SecretStore`. GUI thread only.
class OidcAuth final : public TokenProvider {
public:
    struct Session {
        /// The self-hosted server the session was opened on; empty for the
        /// built-in server.
        QString serverUrl;
        QString clientId;
        // The endpoints are captured at sign-in, so a refresh or a sign-out
        // never needs the discovery document again.
        QString tokenEndpoint;
        QString revocationEndpoint;
        QString endSessionEndpoint;
        QString accessToken;
        QString refreshToken;
        /// Kept solely as the end-session `id_token_hint`.
        QString idToken;
        /// Epoch milliseconds; 0 when the provider named no lifetime, which
        /// counts as already stale.
        qint64 expiresAt = 0;
        /// An opaque local partition for the downloads of this session.
        QString downloadOwner;
    };

    /// Renewed this long before the nominal expiry.
    static constexpr qint64 kExpiryMarginMilliseconds = 60'000;

    using Clock = std::function<qint64()>;

    /// `opener` must outlive this object.
    OidcAuth(std::shared_ptr<HttpTransport> transport, std::shared_ptr<SecretStore> store,
             UrlOpener& opener, Clock now = nullptr);
    ~OidcAuth() override;

    void restore(Reply<bool> reply);

    /// Signs in through the browser. `callbackPort` is the loopback port
    /// the provider's redirect URI names (0 takes any free one, for
    /// tests). `onOpened` hears the sign-in link once the browser has it, so
    /// the page can offer to open it again. `serverUrl` names the self-hosted
    /// server whose provider this is; empty for the built-in server. The
    /// returned call cancels the wait for the browser.
    Call signIn(const AuthConfig& config, quint16 callbackPort,
                std::function<void(QString)> onOpened, SignInReply<std::monostate> reply,
                const QString& serverUrl = {});

    /// Ends the session: forgets it here at once, then (best effort) asks
    /// the provider to revoke the refresh token and opens its sign-out page,
    /// so the browser's single sign-on cookie does not silently sign the
    /// same account back in.
    void signOut(Reply<std::monostate> reply);

    /// Forgets the session on this device only: no revocation, no browser.
    void clear(Reply<std::monostate> reply);

    [[nodiscard]] const std::optional<Session>& session() const noexcept { return session_; }
    void setDownloadOwner(const QString& downloadOwner);

    void accessToken(TokenCallback callback) override;
    void refresh(TokenCallback callback) override;

private:
    void persist();
    void finishRefresh(Result<std::optional<QString>> answer);
    /// The saved session changed or ended: a refresh still in flight was asked
    /// for the old one, so its waiters get `Cancelled` (never the next
    /// session's token) and the next refresh starts a request of its own.
    void endSessionRefresh();

    std::shared_ptr<HttpTransport> transport_;
    std::shared_ptr<SecretStore> store_;
    UrlOpener& opener_;
    Clock now_;
    std::optional<Session> session_;
    bool refreshing_ = false;
    std::vector<TokenCallback> waiting_;
    quint64 generation_ = 0;
};

}  // namespace halo::core
