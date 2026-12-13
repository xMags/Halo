#pragma once

#include <QList>
#include <QtGlobal>

#include <chrono>
#include <optional>
#include <variant>

namespace halo::core::downloads {

/// Rules for a download fetched over several connections: pure bookkeeping,
/// no network and no disk, so each rule is tested on its own.
///
/// A free connection takes the unassigned segment with the most bytes left,
/// and otherwise halves what remains of the busiest one.

/// The most connections one download opens at once.
inline constexpr int kMaxConnections = 8;
/// A segment is split only when this much remains, so both halves are worth a
/// connection. Each connection costs the source a request, which a debrid
/// service counts, so this is larger than a general download manager's.
inline constexpr quint64 kMinSplitBytes = 4ULL * 1024 * 1024;
/// One more connection is allowed this often until the limit is reached.
inline constexpr std::chrono::milliseconds kRampInterval{250};
/// The end of a segment whose source never stated the file's size.
inline constexpr quint64 kUnboundedEnd = ~quint64{0};

/// The planner's view of one segment.
struct PlanSegment {
    quint64 start = 0;
    /// Exclusive.
    quint64 end = 0;
    /// The next byte to receive.
    quint64 position = 0;
    /// A connection serves it, or it waits to be retried.
    bool assigned = false;

    [[nodiscard]] quint64 remaining() const noexcept { return end > position ? end - position : 0; }
};

/// Serve the unassigned segment at `index` from its position.
struct ResumeSegment {
    qsizetype index = 0;
};
/// End the segment at `index` at `at`; the new connection takes the rest.
struct SplitSegment {
    qsizetype index = 0;
    quint64 at = 0;
};
using PlanStep = std::variant<ResumeSegment, SplitSegment>;

/// Work for one newly available connection: an unassigned, incomplete
/// segment, largest remaining first; otherwise the segment with the most
/// bytes left, split at the middle of what remains when that is at least
/// `minSplitBytes`; otherwise nothing, because another connection would not
/// help. Ties go to the earlier segment.
[[nodiscard]] std::optional<PlanStep> chooseWork(const QList<PlanSegment>& segments,
                                                 quint64 minSplitBytes = kMinSplitBytes);

/// How long a refused segment waits before it is asked for again: what the
/// source's Retry-After said, capped at a minute, or else 1, 2 and then 4
/// seconds by attempt (the first attempt is 1).
[[nodiscard]] std::chrono::seconds retryDelay(int attempt,
                                              std::optional<quint64> retryAfterSeconds);

/// How many connections a run may have open. It starts at one, grows by one
/// every ramp interval, and once the source refuses a connection while others
/// still receive, never grows past what it had at that moment again.
class ConnectionBudget {
public:
    using Clock = std::chrono::steady_clock;

    ConnectionBudget(int maximum, std::chrono::milliseconds interval, Clock::time_point now);

    void ramp(Clock::time_point now);
    [[nodiscard]] int allowed() const noexcept { return allowed_; }
    /// The source refused a connection while `live` others kept receiving.
    void refuse(int live);
    /// When the budget grows next, if it still can.
    [[nodiscard]] std::optional<Clock::time_point> nextRamp() const;

private:
    [[nodiscard]] int cap() const noexcept;

    int maximum_;
    std::chrono::milliseconds interval_;
    int allowed_ = 1;
    int ceiling_;
    Clock::time_point nextRamp_;
};

}  // namespace halo::core::downloads
