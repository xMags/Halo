#include "auth/OidcAuth.h"

#include "api/Json.h"
#include "auth/BrowserSignIn.h"
#include "auth/Pkce.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QUrl>

#include <map>
#include <utility>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

Q_LOGGING_CATEGORY(lcOidc, "halo.auth.oidc")

constexpr auto kSecretKey = "session.oidc";

/// What a token endpoint answered, or why it did not.
struct TokenResponse {
    QString accessToken;
    QString refreshToken;
    QString idToken;
    qint64 expiresInSeconds = 0;
};

/// The provider answered and said no (an OAuth error), or the question
/// could not be put.
struct TokenFailure {
    std::optional<std::pair<QString, QString>> refusal;  // code, description
    Error error;
};

using TokenResult = std::expected<TokenResponse, TokenFailure>;

QByteArray encode(const QString& text) {
    return QUrl::toPercentEncoding(text);
}

QByteArray formBody(const std::vector<std::pair<QString, QString>>& fields) {
    QByteArray body;
    for (const auto& [key, value] : fields) {
        if (!body.isEmpty()) {
            body += '&';
        }
        body += encode(key) + '=' + encode(value);
    }
    return body;
}

std::shared_ptr<HttpCall> postForm(HttpTransport& transport, const QString& url,
                                   const std::vector<std::pair<QString, QString>>& fields,
                                   std::function<void(TokenResult)> done) {
    HttpRequest request;
    request.method = "POST";
    request.url = QUrl(url);
    request.headers.append({QByteArrayLiteral("Content-Type"),
                            QByteArrayLiteral("application/x-www-form-urlencoded")});
    request.headers.append({QByteArrayLiteral("Accept"), QByteArrayLiteral("application/json")});
    request.body = formBody(fields);
    return transport.send(std::move(request), [done =
                                                   std::move(done)](Result<HttpResponse> answer) {
        if (!answer) {
            done(std::unexpected(TokenFailure{std::nullopt, std::move(answer.error())}));
            return;
        }
        const QJsonDocument document = QJsonDocument::fromJson(answer->body);
        if (!document.isObject()) {
            done(std::unexpected(TokenFailure{
                std::pair{u"http_%1"_s.arg(answer->status),
                          u"IdP returned a non-JSON response (HTTP %1)"_s.arg(answer->status)},
                Error{ErrorKind::InvalidResponse, u"non-JSON token response"_s, answer->status}}));
            return;
        }
        const QJsonObject body = document.object();
        const std::optional<QString> error = json::optionalString(body, u"error"_s);
        const bool ok = answer->status >= 200 && answer->status < 300;
        if (!ok || error.has_value()) {
            done(std::unexpected(TokenFailure{
                std::pair{error.value_or(u"http_%1"_s.arg(answer->status)),
                          json::optionalString(body, u"error_description"_s).value_or(QString())},
                Error{ErrorKind::ServerStatus, error.value_or(QString()), answer->status}}));
            return;
        }
        TokenResponse response;
        response.accessToken = json::optionalString(body, u"access_token"_s).value_or(QString());
        response.refreshToken = json::optionalString(body, u"refresh_token"_s).value_or(QString());
        response.idToken = json::optionalString(body, u"id_token"_s).value_or(QString());
        response.expiresInSeconds = json::optionalInteger(body, u"expires_in"_s).value_or(0);
        if (response.accessToken.isEmpty()) {
            done(std::unexpected(TokenFailure{
                std::nullopt,
                Error{ErrorKind::InvalidResponse, u"the token response has no access_token"_s}}));
            return;
        }
        done(std::move(response));
    });
}

OidcAuth::Session applyTokens(OidcAuth::Session current, const TokenResponse& tokens, qint64 now) {
    current.accessToken = tokens.accessToken;
    // Providers such as Authentik rotate refresh tokens; the old one stays
    // when the answer omits a new one.
    if (!tokens.refreshToken.isEmpty()) {
        current.refreshToken = tokens.refreshToken;
    }
    if (!tokens.idToken.isEmpty()) {
        current.idToken = tokens.idToken;
    }
    // A missing lifetime counts as already stale, so the next request
    // refreshes instead of trusting an unknown one.
    current.expiresAt = tokens.expiresInSeconds > 0 ? now + tokens.expiresInSeconds * 1000 : 0;
    return current;
}

QByteArray write(const OidcAuth::Session& session) {
    QJsonObject object{
        {u"clientId"_s, session.clientId},
        {u"tokenEndpoint"_s, session.tokenEndpoint},
        {u"accessToken"_s, session.accessToken},
        {u"expiresAt"_s, static_cast<double>(session.expiresAt)},
    };
    const auto put = [&object](const QString& key, const QString& value) {
        if (!value.isEmpty()) {
            object.insert(key, value);
        }
    };
    put(u"serverUrl"_s, session.serverUrl);
    put(u"revocationEndpoint"_s, session.revocationEndpoint);
    put(u"endSessionEndpoint"_s, session.endSessionEndpoint);
    put(u"refreshToken"_s, session.refreshToken);
    put(u"idToken"_s, session.idToken);
    put(u"downloadOwner"_s, session.downloadOwner);
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

std::optional<OidcAuth::Session> read(const QByteArray& bytes) {
    const QJsonObject object = QJsonDocument::fromJson(bytes).object();
    const auto text = [&object](const QString& key) {
        return json::optionalString(object, key).value_or(QString());
    };
    OidcAuth::Session session;
    session.clientId = text(u"clientId"_s);
    session.tokenEndpoint = text(u"tokenEndpoint"_s);
    session.accessToken = text(u"accessToken"_s);
    if (session.clientId.isEmpty() || session.tokenEndpoint.isEmpty() ||
        session.accessToken.isEmpty()) {
        return std::nullopt;
    }
    session.serverUrl = text(u"serverUrl"_s);
    session.revocationEndpoint = text(u"revocationEndpoint"_s);
    session.endSessionEndpoint = text(u"endSessionEndpoint"_s);
    session.refreshToken = text(u"refreshToken"_s);
    session.idToken = text(u"idToken"_s);
    session.downloadOwner = text(u"downloadOwner"_s);
    session.expiresAt = json::optionalInteger(object, u"expiresAt"_s).value_or(0);
    return session;
}

/// One OIDC sign-in across its asynchronous steps. Kept alive by the
/// callbacks that continue it, and by nothing else.
class SignInOperation final : public std::enable_shared_from_this<SignInOperation>,
                              public HttpCall {
public:
    SignInOperation(HttpTransport& transport, UrlOpener& opener, AuthConfig config,
                    QString serverUrl, quint16 callbackPort, std::function<void(QString)> onOpened,
                    std::function<qint64()> now, std::function<void(OidcAuth::Session)> install,
                    SignInReply<std::monostate> reply)
        : transport_(transport),
          opener_(opener),
          config_(std::move(config)),
          serverUrl_(std::move(serverUrl)),
          callbackPort_(callbackPort),
          onOpened_(std::move(onOpened)),
          now_(std::move(now)),
          install_(std::move(install)),
          reply_(std::move(reply)) {}

    void start() {
        QString base = config_.issuer;
        if (!base.endsWith(u'/')) {
            base += u'/';
        }
        HttpRequest request;
        request.method = "GET";
        request.url = QUrl(base + u".well-known/openid-configuration"_s);
        discovery_ =
            transport_.send(request, [self = shared_from_this()](Result<HttpResponse> answer) {
                self->discovered(std::move(answer));
            });
    }

    void cancel() override {
        cancelled_ = true;
        if (discovery_ != nullptr) {
            discovery_->cancel();
        }
        if (browser_ != nullptr) {
            browser_->cancel();
        }
        if (exchange_ != nullptr) {
            exchange_->cancel();
        }
    }

private:
    void fail(SignInFailure failure) {
        if (!std::exchange(open_, false)) {
            return;
        }
        reply_(std::unexpected(std::move(failure)));
    }

    void discovered(Result<HttpResponse> answer) {
        if (cancelled_) {
            fail(loopbackWaitFailure(u"sign-in cancelled"_s));
            return;
        }
        if (!answer) {
            fail({SignInFailureKind::Unreachable, answer.error().message});
            return;
        }
        if (answer->status < 200 || answer->status >= 300) {
            fail({SignInFailureKind::Unreachable,
                  u"IdP discovery failed (HTTP %1)"_s.arg(answer->status)});
            return;
        }
        const QJsonObject document = QJsonDocument::fromJson(answer->body).object();
        const auto endpoint = [&document](const QString& key) {
            return json::optionalString(document, key).value_or(QString());
        };
        authorizationEndpoint_ = endpoint(u"authorization_endpoint"_s);
        tokenEndpoint_ = endpoint(u"token_endpoint"_s);
        if (authorizationEndpoint_.isEmpty() || tokenEndpoint_.isEmpty()) {
            fail({SignInFailureKind::Unreachable,
                  u"IdP discovery document is missing OAuth endpoints"_s});
            return;
        }
        revocationEndpoint_ = endpoint(u"revocation_endpoint"_s);
        endSessionEndpoint_ = endpoint(u"end_session_endpoint"_s);

        state_ = randomToken();
        verifier_ = randomToken();
        browser_ = BrowserSignIn::start(
            opener_, callbackPort_,
            [this](const QString& redirectUri) {
                const std::vector<std::pair<QString, QString>> query{
                    {u"response_type"_s, u"code"_s},
                    {u"client_id"_s, config_.clientId},
                    {u"redirect_uri"_s, redirectUri},
                    {u"scope"_s, config_.scopes.join(u' ')},
                    {u"state"_s, state_},
                    {u"code_challenge"_s, pkceChallenge(verifier_)},
                    {u"code_challenge_method"_s, u"S256"_s},
                };
                return authorizationEndpoint_ + u'?' + QString::fromLatin1(formBody(query));
            },
            onOpened_,
            [self = shared_from_this()](SignInResult<BrowserSignIn::Params> params) {
                self->redirected(std::move(params));
            });
    }

    void redirected(SignInResult<BrowserSignIn::Params> params) {
        if (!params) {
            fail(std::move(params.error()));
            return;
        }
        const auto field = [&params](const QString& key) {
            const auto found = params->find(key);
            return found == params->end() ? QString() : found->second;
        };
        if (!field(u"error"_s).isEmpty()) {
            const QString description = field(u"error_description"_s);
            fail({SignInFailureKind::Unreachable,
                  description.isEmpty() ? u"Sign-in failed: %1"_s.arg(field(u"error"_s))
                                        : description});
            return;
        }
        if (field(u"code"_s).isEmpty()) {
            fail({SignInFailureKind::Unreachable,
                  u"Sign-in failed: no authorization code returned"_s});
            return;
        }
        if (field(u"state"_s) != state_) {
            fail({SignInFailureKind::Unreachable, u"Sign-in failed: state mismatch"_s});
            return;
        }
        exchange_ = postForm(transport_, tokenEndpoint_,
                             {{u"grant_type"_s, u"authorization_code"_s},
                              {u"client_id"_s, config_.clientId},
                              {u"code"_s, field(u"code"_s)},
                              {u"redirect_uri"_s, browser_->redirectUri()},
                              {u"code_verifier"_s, verifier_}},
                             [self = shared_from_this()](TokenResult tokens) {
                                 self->exchanged(std::move(tokens));
                             });
    }

    void exchanged(TokenResult tokens) {
        if (!tokens) {
            fail(tokens.error().refusal.has_value()
                     ? tokenEndpointFailure(tokens.error().refusal->first,
                                            tokens.error().refusal->second)
                     : SignInFailure{SignInFailureKind::Unreachable, tokens.error().error.message});
            return;
        }
        OidcAuth::Session session;
        session.serverUrl = serverUrl_;
        session.clientId = config_.clientId;
        session.tokenEndpoint = tokenEndpoint_;
        session.revocationEndpoint = revocationEndpoint_;
        session.endSessionEndpoint = endSessionEndpoint_;
        if (!std::exchange(open_, false)) {
            return;
        }
        install_(applyTokens(std::move(session), *tokens, now_()));
        reply_(std::monostate{});
    }

    HttpTransport& transport_;
    UrlOpener& opener_;
    AuthConfig config_;
    QString serverUrl_;
    quint16 callbackPort_;
    std::function<void(QString)> onOpened_;
    std::function<qint64()> now_;
    std::function<void(OidcAuth::Session)> install_;
    SignInReply<std::monostate> reply_;
    std::shared_ptr<HttpCall> discovery_;
    std::shared_ptr<BrowserSignIn> browser_;
    std::shared_ptr<HttpCall> exchange_;
    QString authorizationEndpoint_;
    QString tokenEndpoint_;
    QString revocationEndpoint_;
    QString endSessionEndpoint_;
    QString state_;
    QString verifier_;
    bool cancelled_ = false;
    bool open_ = true;
};

}  // namespace

OidcAuth::OidcAuth(std::shared_ptr<HttpTransport> transport, std::shared_ptr<SecretStore> store,
                   UrlOpener& opener, Clock now)
    : transport_(std::move(transport)),
      store_(std::move(store)),
      opener_(opener),
      now_(now ? std::move(now) : Clock([] { return QDateTime::currentMSecsSinceEpoch(); })) {}

OidcAuth::~OidcAuth() = default;

void OidcAuth::restore(Reply<bool> reply) {
    store_->read(QString::fromLatin1(kSecretKey),
                 [this, reply = std::move(reply)](Result<std::optional<QByteArray>> saved) {
                     if (!saved) {
                         reply(std::unexpected(std::move(saved.error())));
                         return;
                     }
                     session_.reset();
                     if (saved->has_value()) {
                         session_ = read(**saved);
                     }
                     endSessionRefresh();
                     reply(session_.has_value());
                 });
}

void OidcAuth::persist() {
    if (!session_.has_value()) {
        return;
    }
    store_->write(
        QString::fromLatin1(kSecretKey), write(*session_), [](Result<std::monostate> done) {
            if (!done) {
                qCWarning(lcOidc) << "could not save the session:" << describe(done.error());
            }
        });
}

Call OidcAuth::signIn(const AuthConfig& config, quint16 callbackPort,
                      std::function<void(QString)> onOpened, SignInReply<std::monostate> reply,
                      const QString& serverUrl) {
    auto operation = std::make_shared<SignInOperation>(
        *transport_, opener_, config, serverUrl, callbackPort, std::move(onOpened), now_,
        [this](Session session) {
            session_ = std::move(session);
            endSessionRefresh();
            persist();
        },
        std::move(reply));
    operation->start();
    return operation;
}

void OidcAuth::signOut(Reply<std::monostate> reply) {
    const std::optional<Session> ended = std::exchange(session_, std::nullopt);
    endSessionRefresh();
    store_->remove(QString::fromLatin1(kSecretKey), std::move(reply));
    if (!ended.has_value()) {
        return;
    }
    if (!ended->refreshToken.isEmpty() && !ended->revocationEndpoint.isEmpty()) {
        // Best effort: offline or a provider that is down still signs this
        // device out through the wipe above.
        static_cast<void>(postForm(*transport_, ended->revocationEndpoint,
                                   {{u"client_id"_s, ended->clientId},
                                    {u"token"_s, ended->refreshToken},
                                    {u"token_type_hint"_s, u"refresh_token"_s}},
                                   [](TokenResult) {}));
    }
    // Revocation only kills the refresh token; the browser still holds the
    // single sign-on cookie, which would silently sign the same account back
    // in. Opening the end-session endpoint (with the id token as a hint, so
    // the provider accepts it) ends that browser session.
    if (!ended->endSessionEndpoint.isEmpty()) {
        QUrl url(ended->endSessionEndpoint);
        if (!ended->idToken.isEmpty()) {
            url = QUrl(ended->endSessionEndpoint + u"?id_token_hint="_s +
                       QString::fromLatin1(encode(ended->idToken)));
        }
        static_cast<void>(opener_.open(url));
    }
}

void OidcAuth::clear(Reply<std::monostate> reply) {
    session_.reset();
    endSessionRefresh();
    store_->remove(QString::fromLatin1(kSecretKey), std::move(reply));
}

void OidcAuth::setDownloadOwner(const QString& downloadOwner) {
    if (!session_.has_value() || session_->downloadOwner == downloadOwner) {
        return;
    }
    session_->downloadOwner = downloadOwner;
    persist();
}

void OidcAuth::accessToken(TokenCallback callback) {
    if (!session_.has_value()) {
        callback(std::optional<QString>());
        return;
    }
    if (now_() < session_->expiresAt - kExpiryMarginMilliseconds) {
        callback(std::optional(session_->accessToken));
        return;
    }
    refresh(std::move(callback));
}

void OidcAuth::refresh(TokenCallback callback) {
    if (!session_.has_value() || session_->refreshToken.isEmpty()) {
        callback(std::optional<QString>());
        return;
    }
    waiting_.push_back(std::move(callback));
    if (refreshing_) {
        return;
    }
    refreshing_ = true;
    const Session current = *session_;
    const quint64 generation = generation_;
    static_cast<void>(postForm(
        *transport_, current.tokenEndpoint,
        {{u"grant_type"_s, u"refresh_token"_s},
         {u"client_id"_s, current.clientId},
         {u"refresh_token"_s, current.refreshToken}},
        [this, current, generation](TokenResult tokens) {
            // The answer applies only while the session it was asked for is
            // still the saved one (same refresh token): after a sign-out, or
            // a sign-in as someone else, a late answer must neither bring
            // the old session back nor end the new one.
            // Its waiters were answered when the session ended.
            if (generation != generation_) {
                return;
            }
            const bool stillCurrent = generation == generation_ && session_.has_value() &&
                                      session_->refreshToken == current.refreshToken;
            const auto currentToken = [this]() -> std::optional<QString> {
                return session_.has_value() ? std::optional(session_->accessToken) : std::nullopt;
            };
            if (tokens) {
                if (!stillCurrent) {
                    finishRefresh(currentToken());
                    return;
                }
                session_ = applyTokens(*session_, *tokens, now_());
                persist();
                finishRefresh(std::optional(session_->accessToken));
                return;
            }
            // invalid_grant: the refresh token is revoked or expired, so
            // the session is dead everywhere, not just flaky here.
            if (tokens.error().refusal.has_value() &&
                tokens.error().refusal->first == u"invalid_grant"_s) {
                if (!stillCurrent) {
                    finishRefresh(currentToken());
                    return;
                }
                session_.reset();
                ++generation_;
                store_->remove(QString::fromLatin1(kSecretKey), [](Result<std::monostate>) {});
                finishRefresh(std::optional<QString>());
                return;
            }
            finishRefresh(std::unexpected(std::move(tokens.error().error)));
        }));
}

void OidcAuth::endSessionRefresh() {
    ++generation_;
    if (refreshing_) {
        finishRefresh(std::unexpected(Error{ErrorKind::Cancelled, u"cancelled"_s}));
    }
}

void OidcAuth::finishRefresh(Result<std::optional<QString>> answer) {
    refreshing_ = false;
    auto waiting = std::exchange(waiting_, {});
    for (auto& callback : waiting) {
        callback(answer);
    }
}

}  // namespace halo::core
