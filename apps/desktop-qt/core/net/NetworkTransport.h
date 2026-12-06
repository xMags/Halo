#pragma once

#include "net/HttpTransport.h"

#include <QNetworkAccessManager>
#include <QObject>

namespace halo::core {

/// `HttpTransport` over `QNetworkAccessManager`. Redirects are followed
/// within the same scheme only, and every request has a total timeout.
/// GUI thread (the thread that owns the manager) only.
class NetworkTransport final : public QObject, public HttpTransport {
    Q_OBJECT

public:
    /// The longest a request may take from send to answer, however the
    /// bytes arrive: a server that trickles them still runs out of time.
    static constexpr int kTimeoutMilliseconds = 30000;
    /// The largest answer taken when the request sets no limit of its own;
    /// far beyond any API answer, a bound against one that never ends.
    static constexpr qint64 kMaxBodyBytes = 64LL * 1024 * 1024;

    explicit NetworkTransport(QObject* parent = nullptr);
    ~NetworkTransport() override;

    [[nodiscard]] std::shared_ptr<HttpCall> send(HttpRequest request,
                                                 HttpCallback callback) override;

private:
    QNetworkAccessManager manager_;
};

}  // namespace halo::core
