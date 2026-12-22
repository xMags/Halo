#include "models/ScreenAwake.h"

namespace halo::app {

ScreenAwake::ScreenAwake(PlaybackSession& playback, mpv::MpvPlayer& player,
                         platform::SleepInhibitor& inhibitor, QObject* parent)
    : QObject(parent), playback_(playback), player_(player), inhibitor_(inhibitor) {
    connect(&playback_, &PlaybackSession::changed, this, &ScreenAwake::update);
    connect(&player_, &mpv::MpvPlayer::pausedChanged, this, &ScreenAwake::update);
    connect(&player_, &mpv::MpvPlayer::endReached, this, &ScreenAwake::update);
    connect(&player_, &mpv::MpvPlayer::playbackErrorChanged, this, &ScreenAwake::update);
}

void ScreenAwake::update() {
    // Playing is a video on and not paused; a finished one holds nothing,
    // and neither does a card in its place ("not ready", "cannot be
    // played", "playing on another screen", a failed load or a stream cut
    // short): mpv is not paused
    // behind those, but nothing is playing.
    const bool showsACard = !playback_.notReady().isEmpty() ||
                            !playback_.refusal().isEmpty() || !player_.playbackError().isEmpty();
    inhibitor_.hold(playback_.active() && !showsACard && !player_.paused());
}

}  // namespace halo::app
