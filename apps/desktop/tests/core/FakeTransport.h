#pragma once

#include "api/TokenProvider.h"
#include "net/HttpTransport.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>

#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace halo::testing {

/// A transport that answers from a script instead of the network. Answers
/// arrive from the event loop, as the interface promises.
class FakeTransport final : public halo::core::HttpTransport {
public:
    using Responder =
        std::function<halo::core::Result<halo::core::HttpResponse>(const halo::core::HttpRequest&)>;

    /// What the next requests are answered with, in order; once the queue
    /// is empty, `fallback` answers.
    std::deque<halo::core::Result<halo::core::HttpResponse>> queue;
    Responder fallback;
    std::vector<halo::core::HttpRequest> requests;
    /// When set, answers are held until `release` is called.
    bool hold = false;

    static halo::core::Result<halo::core::HttpResponse> json(int status, const QJsonObject& body) {
        return text(status, QJsonDocument(body).toJson(QJsonDocument::Compact));
    }

    static halo::core::Result<halo::core::HttpResponse> text(int status, const QByteArray& body) {
        halo::core::HttpResponse response;
        response.status = status;
        response.body = body;
        return response;
    }

    static halo::core::Result<halo::core::HttpResponse> networkFailure() {
        return std::unexpected(halo::core::Error{halo::core::ErrorKind::Network, "offline"});
    }

    [[nodiscard]] std::shared_ptr<halo::core::HttpCall> send(
        halo::core::HttpRequest request, halo::core::HttpCallback callback) override {
        requests.push_back(request);
        auto call = std::make_shared<Call>();
        auto answer = std::make_shared<halo::core::Result<halo::core::HttpResponse>>(
            nextAnswer(requests.back()));
        auto deliver = [call, callback = std::move(callback), answer] {
            if (call->cancelled) {
                callback(std::unexpected(
                    halo::core::Error{halo::core::ErrorKind::Cancelled, "cancelled"}));
                return;
            }
            callback(std::move(*answer));
        };
        if (hold) {
            held_.push_back(std::move(deliver));
        } else {
            QTimer::singleShot(0, std::move(deliver));
        }
        return call;
    }

    /// Delivers every held answer.
    void release() {
        auto held = std::move(held_);
        held_.clear();
        for (auto& deliver : held) {
            deliver();
        }
        hold = false;
    }

private:
    struct Call final : halo::core::HttpCall {
        void cancel() override { cancelled = true; }
        bool cancelled = false;
    };

    halo::core::Result<halo::core::HttpResponse> nextAnswer(
        const halo::core::HttpRequest& request) {
        if (!queue.empty()) {
            auto answer = std::move(queue.front());
            queue.pop_front();
            return answer;
        }
        if (fallback) {
            return fallback(request);
        }
        return std::unexpected(
            halo::core::Error{halo::core::ErrorKind::Network, "no answer scripted"});
    }

    std::vector<std::function<void()>> held_;
};

/// A token provider with a script: what it hands out, and what a refresh
/// answers.
class FakeTokens final : public halo::core::TokenProvider {
public:
    using Answer = halo::core::Result<std::optional<QString>>;

    QString token = QStringLiteral("token-1");
    /// What `refresh` answers next; a token ends up as the current one.
    Answer refreshAnswer = std::optional<QString>(QStringLiteral("token-2"));
    int refreshCount = 0;
    int accessCount = 0;

    void accessToken(halo::core::TokenCallback callback) override {
        ++accessCount;
        callback(std::optional<QString>(token));
    }

    void refresh(halo::core::TokenCallback callback) override {
        ++refreshCount;
        if (refreshAnswer && refreshAnswer->has_value()) {
            token = **refreshAnswer;
        }
        callback(refreshAnswer);
    }
};

}  // namespace halo::testing
