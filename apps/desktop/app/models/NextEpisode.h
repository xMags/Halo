#pragma once

#include "models/AppData.h"
#include "models/PlaybackSession.h"
#include "models/SourcesModel.h"
#include "mpv/MpvPlayer.h"

#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <functional>

namespace halo::app {

/// The episode that follows the one playing. It is asked for as soon as a
/// series episode starts, so the player can show what comes next ("Up next").
/// When the episode ends, and the account has not turned autoplay off, a
/// countdown runs and then the next episode plays: its download when it has
/// one, else the first source the ranking offers; a next episode with no
/// sources opens its sources sheet instead. Nothing starts if the viewer left
/// the video or started another in the meantime. GUI thread only.
class NextEpisode : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    /// A next episode is known.
    Q_PROPERTY(bool available READ available NOTIFY changed FINAL)
    /// `S1 E3`, or empty.
    Q_PROPERTY(QString tag READ tag NOTIFY changed FINAL)
    /// The next episode's own name, or empty.
    Q_PROPERTY(QString title READ title NOTIFY changed FINAL)
    /// Its still, or empty.
    Q_PROPERTY(QString thumbnail READ thumbnail NOTIFY changed FINAL)
    /// The episode playing has ended and the countdown runs.
    Q_PROPERTY(bool counting READ counting NOTIFY changed FINAL)
    /// Seconds left before the next episode plays.
    Q_PROPERTY(int secondsLeft READ secondsLeft NOTIFY changed FINAL)
    /// Why the next episode cannot play (`title`, `text`, ...), once this one
    /// ended; empty otherwise.
    Q_PROPERTY(QVariantMap notice READ notice NOTIFY changed FINAL)
    /// The countdown's length, in seconds.
    Q_PROPERTY(int countdownSeconds READ countdownSeconds CONSTANT FINAL)

public:
    static constexpr int kCountdownSeconds = 8;

    /// The source (`url`, `subtitle`) that plays a video's finished download;
    /// empty when it has none.
    using SavedSource = std::function<QVariantMap(const QString& videoId)>;

    /// All of these outlive this object, and what `savedSource` uses does too.
    NextEpisode(AppData& data, PlaybackSession& playback, SourcesModel& sources,
                mpv::MpvPlayer& player, SavedSource savedSource, QObject* parent = nullptr);

    [[nodiscard]] bool available() const noexcept { return !next_.isEmpty(); }
    [[nodiscard]] QString tag() const;
    [[nodiscard]] QString title() const;
    [[nodiscard]] QString thumbnail() const { return thumbnail_; }
    [[nodiscard]] bool counting() const noexcept { return counting_; }
    [[nodiscard]] int secondsLeft() const noexcept { return secondsLeft_; }
    [[nodiscard]] QVariantMap notice() const { return notice_; }
    [[nodiscard]] static constexpr int countdownSeconds() noexcept { return kCountdownSeconds; }

    /// Plays the next episode now, countdown or not.
    Q_INVOKABLE void playNow();
    /// Stops the countdown; the episode that ended stays on its last frame.
    Q_INVOKABLE void cancel();

signals:
    void changed();
    /// The next episode was asked for while this one plays on, and cannot
    /// play: `notice` says why, as the property does at the end.
    void heldBack(const QVariantMap& notice);
    /// The next episode has no source to play by itself: its sources sheet
    /// should open for `subject`, in place of the player.
    void sourcesNeeded(const QVariantMap& subject);

private:
    void onPlaybackChanged();
    void onEnded();
    /// The viewer sought back from the end: no next episode until it ends again.
    void onEndLeft();
    void onSourcesChanged();
    void ask(const QVariantMap& subject);
    /// The next episode's download as a source; empty when it has none.
    [[nodiscard]] QVariantMap savedNext() const;
    /// Asks for the next episode's sources; `onSourcesChanged` goes on.
    void awaitSources();
    void startCountdown();
    void tick();
    void clear();

    AppData& data_;
    PlaybackSession& playback_;
    SourcesModel& sources_;
    SavedSource savedSource_;
    quint64 generation_ = 0;
    /// The video the next episode was asked for, so a restart is not asked twice.
    QString askedFor_;
    /// What playing the next episode starts with; empty while none is known.
    QVariantMap next_;
    QString thumbnail_;
    /// The subject whose sources are awaited; empty when nothing is.
    QVariantMap awaited_;
    /// The server said this account may not play it now: its sources are
    /// looked at before the countdown promises anything.
    bool held_ = false;
    /// The awaited sources start the countdown, not the episode.
    bool countsDownNext_ = false;
    QVariantMap notice_;
    bool counting_ = false;
    /// The episode stands at its end.
    bool ended_ = false;
    /// The episode ended before its follower was known: count down once it is.
    bool endedWaiting_ = false;
    int secondsLeft_ = kCountdownSeconds;
    QTimer countdown_;
    core::Call call_;
};

}  // namespace halo::app
