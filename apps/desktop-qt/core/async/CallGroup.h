#pragma once

#include "net/HttpTransport.h"

#include <QTimer>

#include <memory>
#include <vector>

namespace halo::core {

/// One handle over an operation made of several calls, some started later:
/// cancelling it cancels every call it holds now and any added afterwards.
/// GUI thread only.
class CallGroup final : public HttpCall {
public:
    void cancel() override {
        if (cancelled_) {
            return;
        }
        cancelled_ = true;
        // Moved out first: a call's cancellation may add to the group.
        const std::vector<std::shared_ptr<HttpCall>> calls = std::move(calls_);
        calls_.clear();
        for (const std::shared_ptr<HttpCall>& call : calls) {
            if (call != nullptr) {
                call->cancel();
            }
        }
    }

    [[nodiscard]] bool cancelled() const noexcept { return cancelled_; }

    /// Holds `call` so a later `cancel` reaches it; a group already cancelled
    /// cancels it at once.
    void add(std::shared_ptr<HttpCall> call) {
        if (call == nullptr) {
            return;
        }
        if (cancelled_) {
            call->cancel();
            return;
        }
        calls_.push_back(std::move(call));
    }

private:
    bool cancelled_ = false;
    std::vector<std::shared_ptr<HttpCall>> calls_;
};

/// A call that is over before it starts: its answer comes from the event
/// loop, and cancelling it does nothing.
class SettledCall final : public HttpCall {
public:
    void cancel() override {}
};

/// Runs `deliver` from the event loop, as every answer must arrive, and
/// returns a handle that has nothing left to cancel.
template <typename Deliver>
std::shared_ptr<HttpCall> settleLater(Deliver deliver) {
    QTimer::singleShot(0, std::move(deliver));
    return std::make_shared<SettledCall>();
}

}  // namespace halo::core
