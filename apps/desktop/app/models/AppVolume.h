#pragma once

#include "mpv/MpvPlayer.h"

#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

namespace halo::app {

/// The player's volume. Once mpv has opened audio, Halo's own entry in the
/// system's mixer carries it: its session in the Windows Volume Mixer, or its
/// stream in the desktop's sound settings on Linux (PipeWire, PulseAudio).
/// mpv's own gain then stays at 100, and the mixer's Halo slider and the
/// player's slider are one control that the system remembers between
/// launches. Before that, or where there is no mixer, it is mpv's gain. The session only exists once audio is flowing, so it is looked
/// for while playing, and followed afterwards so a change in the mixer shows.
/// It is followed only while the player is on screen (`following`): asking
/// the system for the level is not free, and nothing else shows it.
/// GUI thread only.
class AppVolume : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    /// What the slider shows, 0 to `maximum`.
    Q_PROPERTY(int volume READ volume NOTIFY changed FINAL)
    /// 100 with the mixer carrying it; more with mpv's own gain.
    Q_PROPERTY(int maximum READ maximum NOTIFY changed FINAL)
    Q_PROPERTY(bool usesMixer READ usesMixer NOTIFY changed FINAL)
    /// Whether the mixer is followed: set while the player is shown.
    Q_PROPERTY(bool following READ following WRITE setFollowing NOTIFY followingChanged FINAL)

public:
    static constexpr int kMixerMaximum = 100;
    static constexpr int kPlayerMaximum = 130;

    /// `player` outlives this object.
    explicit AppVolume(mpv::MpvPlayer& player, QObject* parent = nullptr);

    [[nodiscard]] int volume() const noexcept { return volume_; }
    [[nodiscard]] int maximum() const noexcept {
        return usesMixer_ ? kMixerMaximum : kPlayerMaximum;
    }
    [[nodiscard]] bool usesMixer() const noexcept { return usesMixer_; }
    [[nodiscard]] bool following() const noexcept { return poll_.isActive(); }
    void setFollowing(bool following);

    /// Sets the level; the player's own mute is lifted by any level above zero.
    Q_INVOKABLE void setVolume(int volume);
    /// Steps the level by `delta` (the arrow keys).
    Q_INVOKABLE void step(int delta);

signals:
    void changed();
    void followingChanged();

private:
    void follow();

    mpv::MpvPlayer& player_;
    QTimer poll_;
    bool usesMixer_ = false;
    int volume_ = 100;
};

}  // namespace halo::app
