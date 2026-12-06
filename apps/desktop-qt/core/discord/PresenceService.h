#pragma once

#include "discord/PresencePolicy.h"

#include <QObject>
#include <QTimer>

#include <functional>
#include <optional>
#include <variant>

namespace halo::core::discord {

/// Delivers one command to Discord. `done` is called once, on the calling
/// thread, from the event loop: true when the command arrived.
class PresenceTransport {
public:
    virtual ~PresenceTransport() = default;
    virtual void send(const QString& applicationId, const QString& payload,
                      std::function<void(bool)> done) = 0;
};

/// The presence service: callers state what is playing and how it is going,
/// and the latest command is delivered, one at a time. Only the newest
/// pending command is kept, so a burst of changes while Discord is slow or
/// closed collapses to what is true now. A failed delivery is tried again
/// after a pause unless something newer has arrived. GUI thread only.
class PresenceService : public QObject {
    Q_OBJECT

public:
    static constexpr int kRetryDelayMs = 5000;

    /// `transport` outlives this object.
    PresenceService(bool enabled, PresenceTransport& transport, int retryDelayMs = kRetryDelayMs,
                    QObject* parent = nullptr);

    /// Turns presence on or off. Off clears what Discord shows; on replays the
    /// activity playback last produced.
    void setEnabled(bool enabled);
    /// A new file is starting: remember what it is, forget the previous one.
    void setMedia(const PresenceMedia& media);
    /// Playback changed. An unchanged activity is not sent again, except every
    /// 15 s while playing so Discord's timer stays anchored to the position.
    void update(const PlaybackSnapshot& snapshot, qint64 nowSeconds);
    /// Playback stopped: clear Discord and forget the media.
    void clear();
    /// Clears Discord and waits for it (at most `timeoutMs`), for the end of
    /// the program. A failed delivery then is not retried.
    void shutdown(int timeoutMs = 1500);

    [[nodiscard]] bool idle() const noexcept { return !inFlight_ && !pending_.has_value(); }

private:
    struct Clear {};
    using Pending = std::variant<Activity, Clear>;

    /// Whether Discord may be showing something of Halo's: an activity it
    /// took, or one on its way. What was only remembered (presence off) or
    /// never reached it (failed, waiting to be tried again) needs no clear,
    /// and asking for one would contact Discord for nothing.
    [[nodiscard]] bool hasAnythingToClear() const;
    void deliver();

    PresenceTransport& transport_;
    int retryDelayMs_;
    QTimer retry_;
    std::optional<PresenceMedia> media_;
    std::optional<Activity> lastActivity_;
    std::optional<Pending> pending_;
    /// What failed and awaits its retry.
    std::optional<Pending> retrying_;
    bool enabled_ = false;
    bool hasPublished_ = false;
    bool inFlight_ = false;
    /// The command on its way shows an activity.
    bool inFlightShows_ = false;
    bool stopping_ = false;
};

}  // namespace halo::core::discord
