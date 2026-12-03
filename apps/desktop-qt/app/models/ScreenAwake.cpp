#include "models/ScreenAwake.h"

namespace halo::app {

ScreenAwake::ScreenAwake(PlaybackSession& playback, mpv::MpvPlayer& player,
                         platform::SleepInhibitor& inhibitor, QObject* parent)
    : QObject(parent), playback_(playback), player_(player), inhibitor_(inhibitor) {
    connect(&playback_, &PlaybackSession::changed, this, &ScreenAwake::update);
    connect(&player_, &mpv::MpvPlayer::pausedChanged, this, &ScreenAwake::update);
    connect(&player_, &mpv::MpvPlayer::endReached, this, &ScreenAwake::update);
}

void ScreenAwake::update() {
    // Playing is a video on and not paused; a finished one holds nothing.
    inhibitor_.hold(playback_.active() && !player_.paused());
}

}  // namespace halo::app
