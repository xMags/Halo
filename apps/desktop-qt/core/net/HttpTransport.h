#pragma once

#include "error/Error.h"

#include <QByteArray>
#include <QList>
#include <QPair>
#include <QString>
#include <QUrl>

#include <functional>
#include <memory>

namespace halo::core {

struct HttpRequest {
    /// `GET`, `PUT`, `POST`, `PATCH` or `DELETE`.
    QByteArray method;
    QUrl url;
    QList<QPair<QByteArray, QByteArray>> headers;
    QByteArray body;
};

struct HttpResponse {
    int status = 0;
    QList<QPair<QByteArray, QByteArray>> headers;
    QByteArray body;

    /// The first header called `name`, compared without regard to case.
    [[nodiscard]] QByteArray header(const QByteArray& name) const;
};

/// A request in flight. Dropping the handle does not stop the request;
/// `cancel` does.
class HttpCall {
public:
    HttpCall() = default;
    HttpCall(const HttpCall&) = delete;
    HttpCall& operator=(const HttpCall&) = delete;
    virtual ~HttpCall() = default;

    /// Calls the request off. Its callback still runs once, with a
    /// `Cancelled` error, unless the answer had already been delivered.
    virtual void cancel() = 0;
};

/// The answer to a request: any HTTP status is a success at this level, and
/// a failure to get an answer at all is `ErrorKind::Network` (or
/// `Cancelled`).
using HttpCallback = std::function<void(Result<HttpResponse>)>;

/// Sends HTTP requests. Implementations deliver every callback exactly once,
/// on the thread that called `send`, from the event loop and never from
/// inside `send` itself.
class HttpTransport {
public:
    HttpTransport() = default;
    HttpTransport(const HttpTransport&) = delete;
    HttpTransport& operator=(const HttpTransport&) = delete;
    virtual ~HttpTransport() = default;

    [[nodiscard]] virtual std::shared_ptr<HttpCall> send(HttpRequest request,
                                                         HttpCallback callback) = 0;
};

}  // namespace halo::core
