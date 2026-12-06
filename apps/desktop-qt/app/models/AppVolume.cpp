#include "models/AppVolume.h"

#include "process/AudioSession.h"

#include <algorithm>
#include <cmath>

namespace halo::app {

AppVolume::AppVolume(mpv::MpvPlayer& player, QObject* parent) : QObject(parent), player_(player) {
    volume_ = static_cast<int>(std::lround(player_.volume()));
    poll_.setInterval(1000);
    connect(&poll_, &QTimer::timeout, this, &AppVolume::follow);
    connect(&player_, &mpv::MpvPlayer::fileLoaded, this, &AppVolume::follow);
    connect(&player_, &mpv::MpvPlayer::volumeChanged, this, [this] {
        if (!usesMixer_) {
            volume_ = static_cast<int>(std::lround(player_.volume()));
            emit changed();
        }
    });
}

void AppVolume::setFollowing(bool following) {
    if (following == poll_.isActive()) {
        return;
    }
    if (following) {
        poll_.start();
        // Caught up at once: the mixer may have moved while nothing looked.
        follow();
    } else {
        poll_.stop();
    }
    emit followingChanged();
}

void AppVolume::follow() {
    const std::optional<platform::SessionVolume> session = platform::readAudioSession();
    if (!session.has_value()) {
        return;
    }
    bool announce = false;
    if (!usesMixer_) {
        // The session exists now: it carries the volume, and mpv's own gain stays at 100.
        usesMixer_ = true;
        player_.setVolume(100.0);
        announce = true;
    }
    const int level = session->muted ? 0 : static_cast<int>(std::lround(session->volume * 100.0F));
    if (level != volume_) {
        volume_ = level;
        announce = true;
    }
    if (announce) {
        emit changed();
    }
}

void AppVolume::setVolume(int volume) {
    const int level = std::clamp(volume, 0, maximum());
    if (level > 0 && player_.muted()) {
        player_.setMuted(false);
    }
    if (usesMixer_ &&
        platform::setAudioSessionVolume(static_cast<float>(level) / 100.0F, level > 0)) {
        volume_ = level;
        emit changed();
        return;
    }
    player_.setVolume(static_cast<double>(level));
    volume_ = level;
    emit changed();
}

void AppVolume::step(int delta) {
    setVolume(volume_ + delta);
}

}  // namespace halo::app
