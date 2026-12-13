#include "net/NetworkTransport.h"

#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QTimer>

#include <utility>

namespace halo::core {

namespace {

class NetworkCall final : public HttpCall {
public:
    explicit NetworkCall(QPointer<QNetworkReply> reply) : reply_(std::move(reply)) {}

    void cancel() override {
        if (reply_ != nullptr) {
            reply_->abort();
        }
    }

private:
    QPointer<QNetworkReply> reply_;
};

HttpResponse readResponse(QNetworkReply& reply) {
    HttpResponse response;
    response.status = reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    response.finalUrl = reply.url();
    for (const auto& [key, value] : reply.rawHeaderPairs()) {
        response.headers.append({key, value});
    }
    response.body = reply.readAll();
    return response;
}

}  // namespace

NetworkTransport::NetworkTransport(QObject* parent) : QObject(parent) {
    manager_.setRedirectPolicy(QNetworkRequest::SameOriginRedirectPolicy);
}

NetworkTransport::~NetworkTransport() = default;

std::shared_ptr<HttpCall> NetworkTransport::send(HttpRequest request, HttpCallback callback) {
    QNetworkRequest networkRequest(request.url);
    const int timeout =
        request.timeoutMilliseconds > 0 ? request.timeoutMilliseconds : kTimeoutMilliseconds;
    // Qt's own timeout only notices a transfer that stops moving.
    networkRequest.setTransferTimeout(timeout);
    for (const auto& [key, value] : request.headers) {
        networkRequest.setRawHeader(key, value);
    }
    if (!request.followRedirects) {
        networkRequest.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                                    QNetworkRequest::ManualRedirectPolicy);
    }

    QNetworkReply* const reply =
        manager_.sendCustomRequest(networkRequest, request.method, request.body);
    // Whichever path answers first wins; the rest are ignored.
    auto delivered = std::make_shared<bool>(false);
    auto deliver = [delivered, callback = std::move(callback)](Result<HttpResponse> answer) {
        if (std::exchange(*delivered, true)) {
            return;
        }
        callback(std::move(answer));
    };

    if (request.headersOnly) {
        connect(reply, &QNetworkReply::metaDataChanged, this, [reply, deliver] {
            if (!reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).isValid()) {
                return;
            }
            HttpResponse response = readResponse(*reply);
            response.body.clear();
            deliver(std::move(response));
            reply->abort();
        });
    }
    // The whole request, start to end: a server sending a byte now and then
    // never trips the transfer timeout above.
    QTimer::singleShot(timeout, reply, [reply, deliver] {
        deliver(std::unexpected(
            Error{ErrorKind::Network, QStringLiteral("the request took too long")}));
        reply->abort();
    });
    const qint64 limit = request.maxBodyBytes > 0 ? request.maxBodyBytes : kMaxBodyBytes;
    connect(reply, &QNetworkReply::downloadProgress, this,
            [reply, deliver, limit](qint64 received, qint64) {
                if (received <= limit) {
                    return;
                }
                deliver(std::unexpected(
                    Error{ErrorKind::InvalidResponse,
                          QStringLiteral("the answer is longer than %1 bytes").arg(limit)}));
                reply->abort();
            });
    connect(reply, &QNetworkReply::finished, this, [reply, deliver = std::move(deliver)] {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::OperationCanceledError) {
            deliver(std::unexpected(Error{ErrorKind::Cancelled, reply->errorString()}));
            return;
        }
        if (reply->error() == QNetworkReply::TimeoutError) {
            deliver(std::unexpected(Error{ErrorKind::Network, reply->errorString()}));
            return;
        }
        // A status line means the server answered, whatever the status.
        if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).isValid()) {
            deliver(readResponse(*reply));
            return;
        }
        deliver(std::unexpected(Error{ErrorKind::Network, reply->errorString()}));
    });
    return std::make_shared<NetworkCall>(QPointer<QNetworkReply>(reply));
}

}  // namespace halo::core
