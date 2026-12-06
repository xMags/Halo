#include "auth/LocalAuth.h"

#include "api/Codec.h"
#include "api/Json.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>

#include <utility>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

Q_LOGGING_CATEGORY(lcLocalAuth, "halo.auth.local")

constexpr auto kSecretKey = "session.local";

Error statusError(const HttpResponse& response, const QString& fallback) {
    const QJsonObject body = QJsonDocument::fromJson(response.body).object();
    const QString message = json::optionalString(body, u"error"_s).value_or(fallback);
    return Error{response.status == 401 ? ErrorKind::Unauthorized : ErrorKind::ServerStatus,
                 message, response.status};
}

QByteArray write(const LocalAuth::Session& session) {
    QJsonObject object{{u"serverUrl"_s, session.serverUrl},
                       {u"token"_s, session.token},
                       {u"expiresAt"_s, static_cast<double>(session.expiresAt)}};
    if (!session.downloadOwner.isEmpty()) {
        object.insert(u"downloadOwner"_s, session.downloadOwner);
    }
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

std::optional<LocalAuth::Session> read(const QByteArray& bytes) {
    const QJsonObject object = QJsonDocument::fromJson(bytes).object();
    const std::optional<QString> serverUrl = json::optionalString(object, u"serverUrl"_s);
    const std::optional<QString> token = json::optionalString(object, u"token"_s);
    const std::optional<qint64> expiresAt = json::optionalInteger(object, u"expiresAt"_s);
    if (!serverUrl.has_value() || !token.has_value() || token->isEmpty() ||
        !expiresAt.has_value()) {
        return std::nullopt;
    }
    return LocalAuth::Session{*serverUrl, *token, *expiresAt,
                              json::optionalString(object, u"downloadOwner"_s).value_or(QString())};
}

}  // namespace

LocalAuth::LocalAuth(std::shared_ptr<HttpTransport> transport, std::shared_ptr<SecretStore> store,
                     Clock now)
    : transport_(std::move(transport)),
      store_(std::move(store)),
      now_(now ? std::move(now) : Clock([] { return QDateTime::currentMSecsSinceEpoch(); })) {}

void LocalAuth::restore(Reply<bool> reply) {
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

void LocalAuth::persist() {
    if (!session_.has_value()) {
        return;
    }
    store_->write(
        QString::fromLatin1(kSecretKey), write(*session_), [](Result<std::monostate> done) {
            if (!done) {
                qCWarning(lcLocalAuth) << "could not save the session:" << describe(done.error());
            }
        });
}

void LocalAuth::postToken(const QString& serverUrl, const QString& path, const QByteArray& body,
                          const std::optional<QString>& bearer, Reply<LocalSessionToken> reply) {
    HttpRequest request;
    request.method = "POST";
    request.url = QUrl(serverUrl + path);
    request.headers.append(
        {QByteArrayLiteral("Content-Type"), QByteArrayLiteral("application/json")});
    if (bearer.has_value()) {
        request.headers.append({QByteArrayLiteral("Authorization"), "Bearer " + bearer->toUtf8()});
    }
    request.body = body;
    // The call is not kept: it ends by itself, and its callback owns what it needs.
    static_cast<void>(transport_->send(
        std::move(request), [reply = std::move(reply)](Result<HttpResponse> answer) {
            if (!answer) {
                reply(std::unexpected(std::move(answer.error())));
                return;
            }
            const QJsonObject object = QJsonDocument::fromJson(answer->body).object();
            if (answer->status < 200 || answer->status >= 300) {
                reply(std::unexpected(
                    statusError(*answer, u"Sign-in failed (HTTP %1)"_s.arg(answer->status))));
                return;
            }
            auto token = readLocalSessionToken(object);
            if (!token) {
                reply(std::unexpected(
                    Error{ErrorKind::ServerStatus,
                          json::optionalString(object, u"error"_s)
                              .value_or(u"Sign-in failed (HTTP %1)"_s.arg(answer->status)),
                          answer->status}));
                return;
            }
            reply(std::move(*token));
        }));
}

void LocalAuth::signIn(const QString& serverUrl, const QString& username, const QString& password,
                       Reply<std::monostate> reply) {
    const QByteArray body =
        QJsonDocument(QJsonObject{{u"username"_s, username}, {u"password"_s, password}})
            .toJson(QJsonDocument::Compact);
    postToken(serverUrl, u"/auth/login"_s, body, std::nullopt,
              [this, serverUrl, reply = std::move(reply)](Result<LocalSessionToken> token) {
                  if (!token) {
                      reply(std::unexpected(std::move(token.error())));
                      return;
                  }
                  session_ = Session{serverUrl, token->token, token->expiresAt, {}};
                  endSessionRefresh();
                  persist();
                  reply(std::monostate{});
              });
}

void LocalAuth::signOut(Reply<std::monostate> reply) {
    session_.reset();
    endSessionRefresh();
    // A refresh still in flight belonged to the session that just ended: its
    // waiters were cancelled and its answer is dropped by the generation check.
    store_->remove(QString::fromLatin1(kSecretKey), std::move(reply));
}

void LocalAuth::setDownloadOwner(const QString& downloadOwner) {
    if (!session_.has_value() || session_->downloadOwner == downloadOwner) {
        return;
    }
    session_->downloadOwner = downloadOwner;
    persist();
}

void LocalAuth::accessToken(TokenCallback callback) {
    if (!session_.has_value()) {
        callback(std::optional<QString>());
        return;
    }
    const QString token = session_->token;
    const qint64 remaining = session_->expiresAt - now_();
    if (remaining <= kExpiryMarginMilliseconds) {
        // Mandatory: past this point the token cannot be used, so failures propagate.
        refresh(std::move(callback));
        return;
    }
    if (remaining <= kProactiveRefreshMilliseconds) {
        // Best effort: the token is still good, so a failure to renew it
        // just hands it back. An empty answer means the server refused the
        // session, which is now cleared.
        refresh([token, callback = std::move(callback)](Result<std::optional<QString>> answer) {
            callback(answer ? std::move(answer)
                            : Result<std::optional<QString>>(std::optional(token)));
        });
        return;
    }
    callback(std::optional(token));
}

void LocalAuth::refresh(TokenCallback callback) {
    if (!session_.has_value()) {
        callback(std::optional<QString>());
        return;
    }
    waiting_.push_back(std::move(callback));
    if (refreshing_) {
        return;
    }
    refreshing_ = true;
    startRefresh();
}

void LocalAuth::startRefresh() {
    const Session current = *session_;
    const quint64 generation = generation_;
    postToken(current.serverUrl, u"/auth/refresh"_s, QByteArray("{}"), current.token,
              [this, current, generation](Result<LocalSessionToken> token) {
                  // The answer applies only while the session it was asked for is
                  // still the saved one: after a sign-out, or a sign-in as someone
                  // else, a late answer must neither bring the old session back
                  // nor end the new one.
                  // Its waiters were answered when the session ended.
                  if (generation != generation_) {
                      return;
                  }
                  const bool stillCurrent = generation == generation_ && session_.has_value() &&
                                            session_->token == current.token &&
                                            session_->serverUrl == current.serverUrl;
                  const auto currentToken = [this]() -> std::optional<QString> {
                      return session_.has_value() ? std::optional(session_->token) : std::nullopt;
                  };
                  if (token) {
                      if (!stillCurrent) {
                          finishRefresh(currentToken());
                          return;
                      }
                      session_->token = token->token;
                      session_->expiresAt = token->expiresAt;
                      persist();
                      finishRefresh(std::optional(session_->token));
                      return;
                  }
                  // A 401 from the refresh endpoint is the local mode's
                  // invalid_grant: the session is dead everywhere, not just here.
                  if (token.error().status == 401) {
                      if (!stillCurrent) {
                          finishRefresh(currentToken());
                          return;
                      }
                      session_.reset();
                      ++generation_;
                      store_->remove(QString::fromLatin1(kSecretKey),
                                     [](Result<std::monostate>) {});
                      finishRefresh(std::optional<QString>());
                      return;
                  }
                  finishRefresh(std::unexpected(std::move(token.error())));
              });
}

void LocalAuth::endSessionRefresh() {
    ++generation_;
    if (refreshing_) {
        finishRefresh(std::unexpected(Error{ErrorKind::Cancelled, u"cancelled"_s}));
    }
}

void LocalAuth::finishRefresh(Result<std::optional<QString>> answer) {
    refreshing_ = false;
    auto waiting = std::exchange(waiting_, {});
    for (auto& callback : waiting) {
        callback(answer);
    }
}

}  // namespace halo::core
