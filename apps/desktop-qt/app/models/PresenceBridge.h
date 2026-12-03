#pragma once

#include "discord/IpcTransport.h"
#include "discord/PresenceService.h"
#include "models/PlaybackSession.h"
#include "mpv/MpvPlayer.h"
#include "sync/LocalPrefs.h"

#include <QObject>
#include <QTimer>

namespace halo::app {

/// Tells Discord what is playing, when the person has turned that on
/// (Settings, off by default). It reads the player once a second and on every
/// change, and hands the service a snapshot; the service decides what to
/// show and what to send. The activity is cleared when playback stops and
/// when the program ends. GUI thread only.
class PresenceBridge : public QObject {
    Q_OBJECT

public:
    /// All of these outlive this object.
    PresenceBridge(core::LocalPrefs& prefs, PlaybackSession& playback, mpv::MpvPlayer& player,
                   QObject* parent = nullptr);

    /// Clears Discord and waits a moment for it; call before the program ends.
    void shutdown();

private:
    void onStarted();
    void onPlaybackChanged();
    void report();
    [[nodiscard]] core::discord::PlaybackSnapshot snapshot() const;

    core::LocalPrefs& prefs_;
    PlaybackSession& playback_;
    mpv::MpvPlayer& player_;
    core::discord::IpcTransport transport_;
    core::discord::PresenceService service_;
    QTimer tick_;
    quint64 fileSerial_ = 0;
    quint64 seekSerial_ = 0;
    bool fileLoaded_ = false;
    bool ended_ = false;
    /// For noticing a jump in the position that playing alone does not explain.
    double lastPosition_ = 0.0;
    qint64 lastSampleMs_ = 0;
    bool playing_ = false;
};

}  // namespace halo::app
