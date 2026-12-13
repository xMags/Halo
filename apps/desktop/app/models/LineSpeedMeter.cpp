#include "models/LineSpeedMeter.h"

#include "rules/Ranking.h"

#include <QLoggingCategory>

namespace halo::app {

namespace {

Q_LOGGING_CATEGORY(lcLine, "halo.line")

/// How often the cache is sampled, as the sampler expects.
constexpr int kTickMs = 1000;

}  // namespace

LineSpeedMeter::LineSpeedMeter(mpv::MpvPlayer& player, core::LocalPrefs& prefs, QObject* parent)
    : QObject(parent), player_(player), prefs_(prefs) {
    clock_.start();
    ticks_.setInterval(kTickMs);
    connect(&ticks_, &QTimer::timeout, this, &LineSpeedMeter::sample);
    connect(&player_, &mpv::MpvPlayer::fileLoaded, this, &LineSpeedMeter::begin);
    connect(&player_, &mpv::MpvPlayer::fileEnded, this, &LineSpeedMeter::finish);
    connect(&player_, &mpv::MpvPlayer::firstFrameReadyChanged, this, [this] {
        if (sampler_.has_value() && player_.firstFrameReady()) {
            sampler_->playbackStarted();
        }
    });
    connect(&player_, &mpv::MpvPlayer::seekPendingChanged, this, [this] {
        if (sampler_.has_value() && player_.seekPending()) {
            sampler_->seeked(clock_.elapsed());
        }
    });
    connect(&player_, &mpv::MpvPlayer::bufferingChanged, this, [this] {
        if (sampler_.has_value()) {
            sampler_->pausedForCache(player_.buffering(), clock_.elapsed());
        }
    });
}

LineSpeedMeter::~LineSpeedMeter() {
    finish();
}

void LineSpeedMeter::begin() {
    finish();
    sampler_.emplace();
    // The first frame may already be up when the load is reported.
    if (player_.firstFrameReady()) {
        sampler_->playbackStarted();
    }
    ticks_.start();
}

void LineSpeedMeter::sample() {
    if (!sampler_.has_value()) {
        return;
    }
    // Without a network cache mpv reports no idle state: no filling cache either.
    sampler_->cacheIdleChanged(player_.propertyString("demuxer-cache-idle") != u"no");
    bool ok = false;
    const double speed = player_.propertyString("cache-speed").toDouble(&ok);
    sampler_->cacheSpeed(ok ? std::optional<double>(speed) : std::nullopt);
    sampler_->tick();
}

void LineSpeedMeter::finish() {
    ticks_.stop();
    if (!sampler_.has_value()) {
        return;
    }
    const core::LineSession session = sampler_->session();
    sampler_.reset();
    const double previous = prefs_.measuredLineMbps();
    const double next = core::foldLineSpeed(previous, session.peakMbps, session.stalled);
    if (next == previous) {
        return;
    }
    prefs_.setMeasuredLineMbps(next);
    qCInfo(lcLine).noquote() << QStringLiteral("line speed now %1 Mbps").arg(next, 0, 'f', 1);
}

}  // namespace halo::app
