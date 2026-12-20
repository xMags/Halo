#include "models/AppVolume.h"

#include "process/AudioSession.h"

#include <QString>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace halo::app {

namespace {

#ifdef Q_OS_LINUX

// Halo's own stream in the desktop's mixer is mpv's audio output: its level
// is the per-app volume GNOME and KDE show. PipeWire's output takes a linear
// gain and those sliders show its cube root (PulseAudio's own scale), which
// its PulseAudio output already speaks; the slider here matches theirs.
bool takesLinearGain(const QString& output) {
    return output == QStringLiteral("pipewire");
}

std::optional<platform::SessionVolume> readSession(const mpv::MpvPlayer& player) {
    const std::optional<mpv::MpvPlayer::OutputLevel> level = player.outputLevel();
    if (!level.has_value()) {
        return std::nullopt;
    }
    const double share = std::clamp(level->percent / 100.0, 0.0, 1.0);
    const double shown = takesLinearGain(level->output) ? std::cbrt(share) : share;
    return platform::SessionVolume{static_cast<float>(shown), level->muted};
}

bool setSession(mpv::MpvPlayer& player, float volume, bool unmute) {
    const std::optional<mpv::MpvPlayer::OutputLevel> level = player.outputLevel();
    if (!level.has_value()) {
        return false;
    }
    const double shown = std::clamp(static_cast<double>(volume), 0.0, 1.0);
    const double share = takesLinearGain(level->output) ? shown * shown * shown : shown;
    return player.setOutputLevel(share * 100.0, unmute);
}

#else

// Halo's session in the Windows Volume Mixer; none elsewhere.
std::optional<platform::SessionVolume> readSession(const mpv::MpvPlayer& /*player*/) {
    return platform::readAudioSession();
}

bool setSession(mpv::MpvPlayer& /*player*/, float volume, bool unmute) {
    return platform::setAudioSessionVolume(volume, unmute);
}

#endif

}  // namespace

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
    const std::optional<platform::SessionVolume> session = readSession(player_);
    if (!session.has_value()) {
        return;
    }
    bool announce = false;
    if (!usesMixer_) {
        // The session exists now: it carries the volume, and mpv's own gain stays at 100.
        usesMixer_ = true;
        player_.setVolume(100.0);
        announce = true;
        // The viewer moved the slider before it existed: that level wins over
        // the one the system remembered.
        if (const std::optional<int> pending = std::exchange(pendingLevel_, std::nullopt);
            pending.has_value() &&
            setSession(player_, static_cast<float>(*pending) / 100.0F, *pending > 0)) {
            volume_ = *pending;
            emit changed();
            return;
        }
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
        setSession(player_, static_cast<float>(level) / 100.0F, level > 0)) {
        volume_ = level;
        emit changed();
        return;
    }
    if (kExpectsMixer && !usesMixer_) {
        pendingLevel_ = level;
    }
    player_.setVolume(static_cast<double>(level));
    volume_ = level;
    emit changed();
}

void AppVolume::step(int delta) {
    setVolume(volume_ + delta);
}

}  // namespace halo::app
