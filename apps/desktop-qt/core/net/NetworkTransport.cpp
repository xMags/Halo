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
    networkRequest.setTransferTimeout(kTimeoutMilliseconds);
    for (const auto& [key, value] : request.headers) {
        networkRequest.setRawHeader(key, value);
    }

    QNetworkReply* const reply =
        manager_.sendCustomRequest(networkRequest, request.method, request.body);

    connect(reply, &QNetworkReply::finished, this, [reply, callback = std::move(callback)] {
        reply->deleteLater();
        // A status line means the server answered, whatever the status.
        const bool answered = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).isValid();
        if (answered) {
            callback(readResponse(*reply));
            return;
        }
        if (reply->error() == QNetworkReply::OperationCanceledError ||
            reply->error() == QNetworkReply::TimeoutError) {
            callback(std::unexpected(Error{reply->error() == QNetworkReply::TimeoutError
                                               ? ErrorKind::Network
                                               : ErrorKind::Cancelled,
                                           reply->errorString()}));
            return;
        }
        callback(std::unexpected(Error{ErrorKind::Network, reply->errorString()}));
    });
    return std::make_shared<NetworkCall>(QPointer<QNetworkReply>(reply));
}

}  // namespace halo::core
