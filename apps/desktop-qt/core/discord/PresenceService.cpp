#include "discord/PresenceService.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QPointer>

#include <algorithm>

namespace halo::core::discord {

PresenceService::PresenceService(bool enabled, PresenceTransport& transport, int retryDelayMs,
                                 QObject* parent)
    : QObject(parent),
      transport_(transport),
      retryDelayMs_(std::max(1, retryDelayMs)),
      enabled_(enabled) {
    retry_.setSingleShot(true);
    retry_.setInterval(retryDelayMs_);
    connect(&retry_, &QTimer::timeout, this, [this] {
        // Tried again unless a newer command arrived in the meantime.
        if (!stopping_ && !pending_.has_value() && retrying_.has_value()) {
            pending_ = std::move(retrying_);
        }
        retrying_.reset();
        deliver();
    });
}

bool PresenceService::hasAnythingToClear() const {
    return hasPublished_ || inFlightShows_;
}

void PresenceService::setEnabled(bool enabled) {
    if (enabled_ == enabled) {
        return;
    }
    enabled_ = enabled;
    retrying_.reset();
    if (enabled) {
        pending_.reset();
        if (lastActivity_.has_value()) {
            pending_ = Pending(*lastActivity_);
            lastActivity_.reset();
        }
    } else {
        const bool needed = hasAnythingToClear();
        pending_.reset();
        if (needed) {
            pending_ = Pending(Clear{});
        }
    }
    deliver();
}

void PresenceService::setMedia(const PresenceMedia& media) {
    media_ = media;
    lastActivity_.reset();
    pending_.reset();
    retrying_.reset();
}

void PresenceService::update(const PlaybackSnapshot& snapshot, qint64 nowSeconds) {
    if (!media_.has_value()) {
        return;
    }
    const std::optional<Activity> activity = buildActivity(*media_, snapshot, nowSeconds);
    if (!activity.has_value()) {
        // Nothing to show right now, but the file is still this one.
        const bool needed = hasAnythingToClear();
        lastActivity_.reset();
        pending_.reset();
        retrying_.reset();
        if (needed) {
            pending_ = Pending(Clear{});
            deliver();
        }
        return;
    }
    if (lastActivity_.has_value()) {
        const qint64 elapsed = nowSeconds - lastActivity_->capturedAt;
        if (lastActivity_->sameIdentity(*activity) &&
            (activity->playback != PlaybackKind::Playing || elapsed < kRefreshSeconds)) {
            return;
        }
    }
    lastActivity_ = activity;
    if (!enabled_) {
        return;
    }
    retrying_.reset();
    pending_ = Pending(*activity);
    deliver();
}

void PresenceService::clear() {
    const bool needed = hasAnythingToClear();
    media_.reset();
    lastActivity_.reset();
    pending_.reset();
    retrying_.reset();
    if (needed) {
        pending_ = Pending(Clear{});
    }
    deliver();
}

void PresenceService::shutdown(int timeoutMs) {
    clear();
    stopping_ = true;
    retry_.stop();
    retrying_.reset();
    deliver();
    // The clear is on its way: give Discord a moment to take it.
    QElapsedTimer waited;
    waited.start();
    while (!idle() && waited.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
}

void PresenceService::deliver() {
    if (inFlight_ || !pending_.has_value()) {
        return;
    }
    const Pending command = *pending_;
    pending_.reset();
    const bool isClear = std::holds_alternative<Clear>(command);
    const QString payload = isClear ? serializeClearActivity(QCoreApplication::applicationPid())
                                    : serializeSetActivity(std::get<Activity>(command),
                                                           QCoreApplication::applicationPid());
    inFlight_ = true;
    inFlightShows_ = !isClear;
    // The answer may come after this service is gone.
    const QPointer<PresenceService> self(this);
    transport_.send(QString::fromLatin1(kApplicationId), payload,
                    [self, command, isClear](bool sent) {
                        PresenceService* const that = self.data();
                        if (that == nullptr) {
                            return;
                        }
                        that->inFlight_ = false;
                        that->inFlightShows_ = false;
                        if (sent) {
                            that->hasPublished_ = !isClear;
                            that->deliver();
                            return;
                        }
                        if (that->stopping_) {
                            return;
                        }
                        // A newer command takes the place of the one that failed.
                        if (that->pending_.has_value()) {
                            that->deliver();
                            return;
                        }
                        that->retrying_ = command;
                        that->retry_.start();
                    });
}

}  // namespace halo::core::discord
