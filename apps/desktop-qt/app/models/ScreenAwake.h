#pragma once

#include "models/PlaybackSession.h"
#include "mpv/MpvPlayer.h"
#include "process/SleepInhibitor.h"

#include <QObject>

namespace halo::app {

/// Holds the display awake while a video plays and releases it on pause,
/// stop and exit. GUI thread only.
class ScreenAwake : public QObject {
    Q_OBJECT

public:
    /// All of these outlive this object.
    ScreenAwake(PlaybackSession& playback, mpv::MpvPlayer& player,
                platform::SleepInhibitor& inhibitor, QObject* parent = nullptr);

private:
    void update();

    PlaybackSession& playback_;
    mpv::MpvPlayer& player_;
    platform::SleepInhibitor& inhibitor_;
};

}  // namespace halo::app
