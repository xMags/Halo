#pragma once

#include "api/HaloClient.h"
#include "api/Types.h"
#include "sync/ClientSource.h"

#include <QList>
#include <QSettings>

#include <memory>
#include <optional>

namespace halo::core {

/// Watch progress that has not reached the backend yet, kept on this PC.
///
/// The player stages its position here every couple of seconds and before
/// every report, and a report sends everything staged and removes what was
/// accepted. So progress survives the two ways it used to be lost: the window
/// closing mid-playback (nothing runs at that point, but the last staged
/// position is already on disk and goes out at the next launch), and a report
/// that fails, such as every report while a download plays offline.
///
/// Rows keep the `updatedAt` of the moment they were watched, so a row sent
/// late still loses to anything newer the account already has. The outbox
/// belongs to one backend (an account): it is cleared whenever the account
/// changes. The same rules as the retired Tauri client's `src/player/watchOutbox.ts`.
class WatchOutbox {
public:
    /// Far more videos than one sitting leaves unsent; a bound against a
    /// store that only ever grows.
    static constexpr qsizetype kMaxPending = 200;

    /// `settings` outlives this object.
    explicit WatchOutbox(QSettings& settings);

    /// `incoming` over `pending`, one row per video: the newer `updatedAt`
    /// wins, a tie keeps what was there. Newest last; when over the bound the
    /// oldest rows are dropped.
    [[nodiscard]] static QList<WatchState> mergePending(const QList<WatchState>& pending,
                                                        const QList<WatchState>& incoming);

    /// `state` as the server accepts it, so one row can never fail a whole
    /// report: a blank name and a poster that is not a web address are left
    /// out, a long name is cut to the 512 characters allowed, and a position
    /// or length that is not a number reads as zero.
    [[nodiscard]] static WatchState uploadable(WatchState state);

    /// `pending` without the rows `sent` covered. A row staged again since,
    /// with a newer time, stays.
    [[nodiscard]] static QList<WatchState> withoutSettled(const QList<WatchState>& pending,
                                                          const QList<WatchState>& sent);

    void stage(const QList<WatchState>& states);
    [[nodiscard]] QList<WatchState> pending() const;
    /// Call once the backend has accepted `sent`.
    void settle(const QList<WatchState>& sent);
    /// Forgets everything staged, and whose it was, as when the account
    /// changes. A report still in flight then settles nothing and answers
    /// `Cancelled`.
    void clear();

    /// The account the staged rows belong to, as the session's opaque
    /// download owner names it; empty when not known (rows from an earlier
    /// build, or none learned yet). Kept on this PC with the rows.
    [[nodiscard]] QString owner() const;
    void setOwner(const QString& owner);

    /// Stages `states`, sends everything staged and settles what the server
    /// accepted: a report that fails therefore goes out with the next one
    /// instead of being lost. When the server refuses a report outright
    /// (400, 413, 422), its rows are sent again in halves, so the rows it
    /// takes are kept and only a row it refuses on its own is dropped:
    /// sending that one again cannot succeed and would hold back every row
    /// staged after it. An empty report just sends what is waiting.
    /// The answer is the server's list of watch states after the last request
    /// it accepted, or nothing when nothing was staged and no request was
    /// made. `client` is asked again before every request, since a report
    /// can outlive a session. The outbox must outlive the call.
    Call report(ClientSource client, const QList<WatchState>& states,
                Reply<std::optional<QList<WatchState>>> reply);

private:
    struct Sending;
    class SendingCall;

    /// Sends the next batch of `sending`, or answers once none is left.
    void sendNext(const std::shared_ptr<Sending>& sending);
    void write(const QList<WatchState>& states);

    QSettings& settings_;
    /// Moves on with every `clear`: the rows a report sent belong to the
    /// account they were staged under.
    quint64 epoch_ = 0;
};

}  // namespace halo::core
