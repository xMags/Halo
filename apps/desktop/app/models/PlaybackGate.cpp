#include "models/PlaybackGate.h"

#include <QSysInfo>

#include <chrono>

namespace halo::app {

PlaybackGate::PlaybackGate(AppData& data, Now now, QObject* parent)
    : QObject(parent), data_(data), now_(std::move(now)) {
    connect(&reportTimer_, &QTimer::timeout, this, &PlaybackGate::report);
}

void PlaybackGate::enter(const QString& url, const QString& takeOver, Answer answer) {
    leave();
    const core::Capabilities offered = data_.capabilities.capabilities();
    if (data_.client() == nullptr || !offered.playbackRules ||
        !core::isServerPlayLink(url, offered.playLinks)) {
        answer(std::nullopt);
        return;
    }
    link_ = url;
    const quint64 generation = generation_;
    // Whichever comes first, the answer or the end of the wait, settles it.
    const auto settled = std::make_shared<bool>(false);
    const auto settle = [this, generation, settled,
                         answer = std::move(answer)](const core::PlaybackVerdict& verdict) {
        if (generation != generation_) {
            return;
        }
        if (*settled) {
            // Late: the link already plays, so only the reports follow it.
            if (verdict.allowed) {
                follow(verdict);
            }
            return;
        }
        *settled = true;
        if (!verdict.allowed) {
            forget();
            answer(verdict.notice);
            return;
        }
        entered_ = true;
        follow(verdict);
        answer(std::nullopt);
    };
    QTimer::singleShot(kAskMilliseconds, this, [settled, settle] {
        if (!*settled) {
            settle({});
        }
    });
    send(core::PlaybackState::Start, takeOver,
         [settle](core::Result<core::PlaybackVerdict> verdict) {
             settle(verdict.value_or(core::PlaybackVerdict{}));
         });
}

void PlaybackGate::report() {
    if (!entered_ || !reportTimer_.isActive()) {
        return;
    }
    const core::PlaybackState state =
        now_().paused ? core::PlaybackState::Paused : core::PlaybackState::Playing;
    send(state, {}, [this, generation = generation_](core::Result<core::PlaybackVerdict> verdict) {
        // A report that did not arrive is made up for by the next one.
        if (generation != generation_ || !verdict) {
            return;
        }
        if (verdict->allowed) {
            follow(*verdict);
            return;
        }
        const core::PlaybackNotice notice = *verdict->notice;
        forget();
        emit takenOver(notice);
    });
}

void PlaybackGate::leave() {
    if (!link_.isEmpty()) {
        send(core::PlaybackState::Stopped, {}, [](const core::Result<core::PlaybackVerdict>&) {});
    }
    forget();
}

void PlaybackGate::send(core::PlaybackState state, const QString& takeOver,
                        core::Reply<core::PlaybackVerdict> reply) {
    core::HaloClient* const client = data_.client();
    if (client == nullptr) {
        return;
    }
    core::PlaybackReport report;
    report.link = link_;
    report.state = state;
    report.device = QSysInfo::machineHostName();
    report.takeOver = takeOver;
    report.positionSec = state == core::PlaybackState::Start ? 0.0 : now_().positionSec;
    static_cast<void>(client->reportPlayback(report, std::move(reply)));
}

void PlaybackGate::follow(const core::PlaybackVerdict& verdict) {
    if (!verdict.reportEverySeconds.has_value()) {
        reportTimer_.stop();
        return;
    }
    const std::chrono::milliseconds every = std::chrono::seconds(*verdict.reportEverySeconds);
    if (!reportTimer_.isActive() || reportTimer_.intervalAsDuration() != every) {
        reportTimer_.start(every);
    }
}

void PlaybackGate::forget() {
    ++generation_;
    link_.clear();
    entered_ = false;
    reportTimer_.stop();
}

}  // namespace halo::app
