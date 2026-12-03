#pragma once

#include "models/AppData.h"
#include "models/PlaybackSession.h"
#include "models/SourcesModel.h"
#include "mpv/MpvPlayer.h"

#include <QObject>

namespace halo::app {

/// Carries on with the next episode when a series episode ends: asks the
/// server which video follows, loads its sources and plays the first the
/// ranking offers, as long as the account has not turned autoplay off.
/// Nothing starts if the viewer left the video or started another in the
/// meantime. GUI thread only.
class NextEpisode : public QObject {
    Q_OBJECT

public:
    /// All of these outlive this object.
    NextEpisode(AppData& data, PlaybackSession& playback, SourcesModel& sources,
                mpv::MpvPlayer& player, QObject* parent = nullptr);

private:
    void onEnded();
    void load(const QVariantMap& subject);
    void onSourcesChanged();

    AppData& data_;
    PlaybackSession& playback_;
    SourcesModel& sources_;
    quint64 generation_ = 0;
    /// The subject whose sources are awaited; empty when nothing is.
    QVariantMap awaited_;
    core::Call call_;
};

}  // namespace halo::app
