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
    /// The request ends as soon as the headers are in: the answer has the
    /// status and headers and an empty body, and the rest of the transfer is
    /// dropped. For asking what a link is without downloading it.
    bool headersOnly = false;
    /// A body longer than this (when above zero) fails the request instead
    /// of being downloaded: a ranged request answered with the whole file
    /// must not fetch gigabytes. The failure is `ErrorKind::InvalidResponse`.
    qint64 maxBodyBytes = 0;
    /// Overrides the transport's total timeout when above zero.
    int timeoutMilliseconds = 0;
    /// When false, a redirect is not followed: it is the answer, status and
    /// `Location` header, for a caller that follows hops itself and decides
    /// what each carries. The default follows redirects within the origin;
    /// `sendAcrossHosts` follows them to other hosts.
    bool followRedirects = true;
};

struct HttpResponse {
    int status = 0;
    /// Where the request ended up after redirects.
    QUrl finalUrl;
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
