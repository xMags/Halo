#include "models/PresenceBridge.h"

#include <QDateTime>

#include <cmath>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// The position moving this far from where playing would have taken it is a seek.
constexpr double kSeekToleranceSeconds = 2.5;

}  // namespace

PresenceBridge::PresenceBridge(core::LocalPrefs& prefs, PlaybackSession& playback,
                               mpv::MpvPlayer& player, QObject* parent)
    : QObject(parent),
      prefs_(prefs),
      playback_(playback),
      player_(player),
      service_(prefs.discordPresence(), transport_) {
    tick_.setInterval(1000);
    connect(&tick_, &QTimer::timeout, this, &PresenceBridge::report);
    connect(&playback_, &PlaybackSession::started, this, [this] { onStarted(); });
    connect(&playback_, &PlaybackSession::changed, this, &PresenceBridge::onPlaybackChanged);
    connect(&player_, &mpv::MpvPlayer::fileLoaded, this, [this] {
        fileLoaded_ = true;
        ++fileSerial_;
        report();
    });
    connect(&player_, &mpv::MpvPlayer::endReached, this, [this] {
        ended_ = true;
        report();
    });
    // Sought back from the end: it is playing again.
    connect(&player_, &mpv::MpvPlayer::endLeft, this, [this] {
        ended_ = false;
        report();
    });
    connect(&player_, &mpv::MpvPlayer::pausedChanged, this, &PresenceBridge::report);
    connect(&player_, &mpv::MpvPlayer::bufferingChanged, this, &PresenceBridge::report);
    connect(&player_, &mpv::MpvPlayer::speedChanged, this, &PresenceBridge::report);
    connect(&prefs_, &core::LocalPrefs::changed, this,
            [this](const QString&) { service_.setEnabled(prefs_.discordPresence()); });
}

void PresenceBridge::shutdown() {
    tick_.stop();
    service_.shutdown();
}

void PresenceBridge::onStarted() {
    const QVariantMap subject = playback_.subject();
    core::discord::PresenceMedia media;
    media.title = subject.value(u"title"_s).toString();
    media.showName = subject.value(u"showName"_s).toString();
    media.episodeLabel = subject.value(u"episodeLabel"_s).toString();
    media.mediaType = subject.value(u"type"_s).toString();
    media.posterUrl = subject.value(u"poster"_s).toString();
    // A new file: nothing shows until mpv has loaded it.
    fileLoaded_ = false;
    ended_ = false;
    fileSerial_ = 0;
    ++seekSerial_;
    lastPosition_ = 0.0;
    lastSampleMs_ = QDateTime::currentMSecsSinceEpoch();
    service_.setMedia(media);
    tick_.start();
}

void PresenceBridge::onPlaybackChanged() {
    if (!playback_.active()) {
        tick_.stop();
        service_.clear();
    }
}

core::discord::PlaybackSnapshot PresenceBridge::snapshot() const {
    core::discord::PlaybackSnapshot state;
    // Nothing is watched behind the card of a screen another one took over.
    state.fileSerial = fileLoaded_ && playback_.refusal().isEmpty() ? fileSerial_ : 0;
    state.seekSerial = seekSerial_;
    state.ended = ended_;
    state.buffering = player_.buffering();
    state.paused = player_.paused();
    state.positionSeconds = player_.position();
    state.durationSeconds = player_.duration();
    state.speed = player_.speed();
    return state;
}

void PresenceBridge::report() {
    if (!playback_.active()) {
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const double position = player_.position();
    // Playing moves the position by the time passed (at the speed); anything
    // else is a seek, which re-anchors Discord's timer.
    const double expected =
        lastPosition_ + (player_.paused() ? 0.0 : (now - lastSampleMs_) / 1000.0 * player_.speed());
    if (std::abs(position - expected) > kSeekToleranceSeconds) {
        ++seekSerial_;
    }
    lastPosition_ = position;
    lastSampleMs_ = now;
    service_.update(snapshot(), now / 1000);
}

}  // namespace halo::app
