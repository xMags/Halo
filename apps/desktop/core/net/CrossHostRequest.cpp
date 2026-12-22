#include "net/CrossHostRequest.h"

#include "downloads/Redirect.h"

#include <QElapsedTimer>

#include <algorithm>
#include <utility>

namespace halo::core {

namespace {

class CrossHostCall final : public HttpCall, public std::enable_shared_from_this<CrossHostCall> {
public:
    CrossHostCall(const std::shared_ptr<HttpTransport>& transport, HttpRequest request,
                  HttpCallback callback)
        : transport_(transport),
          request_(std::move(request)),
          callback_(std::move(callback)),
          timeout_(request_.timeoutMilliseconds) {
        request_.followRedirects = false;
        elapsed_.start();
    }

    void send() {
        const std::shared_ptr<HttpTransport> transport = transport_.lock();
        if (transport == nullptr) {
            answered(std::unexpected(Error{ErrorKind::Cancelled, {}}));
            return;
        }
        hop_ = transport->send(request_, [self = shared_from_this()](Result<HttpResponse> answer) {
            self->answered(std::move(answer));
        });
    }

    void cancel() override {
        if (hop_ != nullptr) {
            hop_->cancel();
        }
    }

private:
    void answered(Result<HttpResponse> answer) {
        if (answer.has_value() && downloads::isRedirectStatus(answer->status)) {
            const auto target = downloads::nextRedirectTarget(
                request_.url, QString::fromLatin1(answer->header("location")), hops_);
            if (target.has_value()) {
                follow(*target);
                return;
            }
        }
        if (answer.has_value() && answer->finalUrl.isEmpty()) {
            answer->finalUrl = request_.url;
        }
        // Let go first: the callback often holds whoever holds this call.
        const HttpCallback callback = std::exchange(callback_, nullptr);
        callback(std::move(answer));
    }

    void follow(const downloads::RedirectTarget& target) {
        ++hops_;
        request_.url = target.url;
        if (!target.sameOrigin) {
            request_.headers.removeIf([](const auto& header) { return !isPlain(header.first); });
        }
        if (timeout_ > 0) {
            // At least one: zero would mean the transport's own, longer, limit.
            request_.timeoutMilliseconds =
                std::max(1, timeout_ - static_cast<int>(elapsed_.elapsed()));
        }
        send();
    }

    static bool isPlain(const QByteArray& header) {
        return header.compare("accept", Qt::CaseInsensitive) == 0 ||
               header.compare("range", Qt::CaseInsensitive) == 0;
    }

    /// Not owned: letting the last owner go inside an answer would destroy the
    /// transport while it is giving it.
    std::weak_ptr<HttpTransport> transport_;
    HttpRequest request_;
    HttpCallback callback_;
    std::shared_ptr<HttpCall> hop_;
    QElapsedTimer elapsed_;
    int timeout_ = 0;
    int hops_ = 0;
};

}  // namespace

std::shared_ptr<HttpCall> sendAcrossHosts(const std::shared_ptr<HttpTransport>& transport,
                                          HttpRequest request, HttpCallback callback) {
    auto call =
        std::make_shared<CrossHostCall>(transport, std::move(request), std::move(callback));
    call->send();
    return call;
}

}  // namespace halo::core
