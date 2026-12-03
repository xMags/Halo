#include "downloads/SegmentPlan.h"

#include <algorithm>

namespace halo::core::downloads {

namespace {
constexpr std::chrono::seconds kMaxRetryAfter{60};
}

std::optional<PlanStep> chooseWork(const QList<PlanSegment>& segments, quint64 minSplitBytes) {
    std::optional<qsizetype> bestIdle;
    std::optional<qsizetype> bestBusy;
    for (qsizetype index = 0; index < segments.size(); ++index) {
        const PlanSegment& segment = segments.at(index);
        if (segment.remaining() == 0) {
            continue;
        }
        std::optional<qsizetype>& best = segment.assigned ? bestBusy : bestIdle;
        if (!best.has_value() || segment.remaining() > segments.at(*best).remaining()) {
            best = index;
        }
    }
    if (bestIdle.has_value()) {
        return ResumeSegment{*bestIdle};
    }
    if (!bestBusy.has_value()) {
        return std::nullopt;
    }
    const PlanSegment& busy = segments.at(*bestBusy);
    const quint64 remaining = busy.remaining();
    if (remaining < minSplitBytes) {
        return std::nullopt;
    }
    return SplitSegment{*bestBusy, busy.position + remaining / 2};
}

std::chrono::seconds retryDelay(int attempt, std::optional<quint64> retryAfterSeconds) {
    if (retryAfterSeconds.has_value()) {
        const quint64 capped =
            std::min<quint64>(*retryAfterSeconds, static_cast<quint64>(kMaxRetryAfter.count()));
        return std::chrono::seconds(static_cast<std::chrono::seconds::rep>(capped));
    }
    const int shift = std::min(std::max(attempt - 1, 0), 2);
    return std::chrono::seconds(1 << shift);
}

ConnectionBudget::ConnectionBudget(int maximum, std::chrono::milliseconds interval,
                                   Clock::time_point now)
    : maximum_(std::max(maximum, 1)),
      interval_(interval),
      ceiling_(std::max(maximum, 1)),
      nextRamp_(now + interval) {}

int ConnectionBudget::cap() const noexcept {
    return std::min(maximum_, ceiling_);
}

void ConnectionBudget::ramp(Clock::time_point now) {
    if (allowed_ < cap() && now >= nextRamp_) {
        ++allowed_;
        nextRamp_ = now + interval_;
    }
}

void ConnectionBudget::refuse(int live) {
    ceiling_ = std::min(ceiling_, std::max(live, 1));
    allowed_ = std::min(allowed_, ceiling_);
}

std::optional<ConnectionBudget::Clock::time_point> ConnectionBudget::nextRamp() const {
    if (allowed_ < cap()) {
        return nextRamp_;
    }
    return std::nullopt;
}

}  // namespace halo::core::downloads
