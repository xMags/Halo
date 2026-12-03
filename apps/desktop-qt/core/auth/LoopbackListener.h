#pragma once

#include "auth/SignInFailure.h"

#include <QObject>
#include <QString>
#include <QTcpServer>
#include <QTimer>

#include <functional>
#include <map>

namespace halo::core {

/// The browser half of an RFC 8252 sign-in: a one-shot listener on the
/// loopback address that the identity provider redirects the browser to.
/// The port is fixed in production because the provider registers exact
/// redirect URIs; tests ask for any free port.
///
/// It is bound before the browser opens, so the redirect can never race
/// the bind. One redirect per listener: the first request for `/callback`
/// ends the wait, `/cancel` cancels it, anything else (the browser also
/// asks for a favicon) is answered 404 and ignored, and five minutes without
/// a redirect times out. GUI thread only.
class LoopbackListener final : public QObject {
    Q_OBJECT

public:
    /// What the redirect carried: its query parameters.
    using Params = std::map<QString, QString>;
    using Done = std::function<void(SignInResult<Params>)>;

    /// The port the production redirect URI names.
    static constexpr quint16 kCallbackPort = 17871;
    static constexpr int kTimeoutMilliseconds = 300'000;

    /// `port` 0 takes any free port.
    explicit LoopbackListener(quint16 port = kCallbackPort, QObject* parent = nullptr);
    ~LoopbackListener() override;

    /// Binds the port. `Unreachable` when it is taken.
    [[nodiscard]] SignInResult<void> listen();

    /// The redirect URI to register with the provider's request.
    [[nodiscard]] QString redirectUri() const;

    /// Waits for the redirect; `done` runs once.
    void wait(Done done);

    /// Calls the wait off; `done` then runs with `Cancelled`.
    void cancel();

    /// The page the browser lands on, for a callback with this query. A
    /// provider that refused sends an `error` parameter instead of a code,
    /// and that tab must not claim a sign-in the app is about to report as
    /// declined. Nothing from the request reaches the page.
    [[nodiscard]] static QByteArray callbackPage(const QString& query);

private:
    void onConnection();
    void finish(SignInResult<Params> result);

    QTcpServer server_;
    QTimer timeout_;
    quint16 port_;
    quint16 boundPort_ = 0;
    Done done_;
};

}  // namespace halo::core
