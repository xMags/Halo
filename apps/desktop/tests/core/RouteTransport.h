#pragma once

#include "net/HttpTransport.h"

#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <QTimer>

#include <memory>
#include <utility>
#include <vector>

namespace halo::testing {

/// A transport that answers by exact URL, as an add-on host would: a route
/// answers its JSON (or status), a hanging route answers only once it is
/// cancelled, and anything else is a 404. Every URL asked is recorded.
/// Answers arrive from the event loop, as the interface promises.
class RouteTransport final : public halo::core::HttpTransport {
public:
    struct Route {
        int status = 200;
        QByteArray body;
        /// Never answers until cancelled, as a stalled add-on.
        bool hang = false;
        /// Where a redirect leads; the caller follows it, as this one never does.
        QByteArray location{};
    };

    QHash<QString, Route> routes;
    QStringList calls;
    std::vector<halo::core::HttpRequest> requests;

    void json(const QString& url, const QJsonObject& body, int status = 200) {
        routes.insert(url, Route{status, QJsonDocument(body).toJson(QJsonDocument::Compact), false});
    }

    void text(const QString& url, const QByteArray& body, int status = 200) {
        routes.insert(url, Route{status, body, false});
    }

    void redirect(const QString& url, const QString& to) {
        routes.insert(url, Route{307, {}, false, to.toUtf8()});
    }

    void hang(const QString& url) { routes.insert(url, Route{0, {}, true}); }

    /// Answers everything left hanging so far; what comes later still hangs.
    void answerHung(const QJsonObject& body) {
        halo::core::HttpResponse response;
        response.status = 200;
        response.body = QJsonDocument(body).toJson(QJsonDocument::Compact);
        for (const std::shared_ptr<Call>& call : std::exchange(hung_, {})) {
            QTimer::singleShot(0, [call, response] { call->deliver(response); });
        }
    }

    /// How many of the recorded calls start with `prefix`.
    [[nodiscard]] int callsTo(const QString& prefix) const {
        int count = 0;
        for (const QString& call : calls) {
            count += call.startsWith(prefix) ? 1 : 0;
        }
        return count;
    }

    [[nodiscard]] std::shared_ptr<halo::core::HttpCall> send(
        halo::core::HttpRequest request, halo::core::HttpCallback callback) override {
        const QString url = request.url.toString(QUrl::FullyEncoded);
        calls.append(url);
        requests.push_back(request);
        auto call = std::make_shared<Call>();
        call->callback = std::move(callback);
        const auto found = routes.constFind(url);
        if (found != routes.constEnd() && found->hang) {
            hung_.push_back(call);
            return call;
        }
        halo::core::HttpResponse response;
        response.finalUrl = request.url;
        if (found == routes.constEnd()) {
            response.status = 404;
            response.body = QByteArrayLiteral("not found");
        } else {
            response.status = found->status;
            response.body = found->body;
            if (!found->location.isEmpty()) {
                response.headers.append({QByteArrayLiteral("Location"), found->location});
            }
        }
        QTimer::singleShot(0, [call, response] { call->deliver(response); });
        return call;
    }

private:
    struct Call final : halo::core::HttpCall {
        void cancel() override {
            if (callback == nullptr) {
                return;
            }
            auto pending = std::move(callback);
            callback = nullptr;
            QTimer::singleShot(0, [pending] {
                pending(std::unexpected(
                    halo::core::Error{halo::core::ErrorKind::Cancelled, QStringLiteral("cancelled")}));
            });
        }

        void deliver(const halo::core::HttpResponse& response) {
            if (callback == nullptr) {
                return;
            }
            auto pending = std::move(callback);
            callback = nullptr;
            pending(response);
        }

        halo::core::HttpCallback callback;
    };

    std::vector<std::shared_ptr<Call>> hung_;
};

}  // namespace halo::testing
