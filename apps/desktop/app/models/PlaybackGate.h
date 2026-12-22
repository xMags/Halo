#pragma once

#include "models/AppData.h"

#include <QObject>
#include <QString>
#include <QTimer>

#include <functional>
#include <memory>
#include <optional>

namespace halo::app {

/// Asks the server before one of its own links plays, and tells it how
/// playback goes on for as long as it wants to know, which is how it keeps
/// an account to its number of screens. Add-ons' own links and saved files
/// are never asked about. When the server cannot be reached the link just
/// plays: opening it asks the server again. GUI thread only.
class PlaybackGate : public QObject {
    Q_OBJECT

public:
    /// How long a start waits for the answer before it goes ahead.
    static constexpr int kAskMilliseconds = 6000;

    /// Where playback is, read at each report.
    struct Moment {
        bool paused = false;
        double positionSec = 0.0;
    };
    using Now = std::function<Moment()>;
    /// Nothing when the link may play.
    using Answer = std::function<void(std::optional<core::PlaybackNotice>)>;

    PlaybackGate(AppData& data, Now now, QObject* parent = nullptr);

    /// Asks whether `url` may play, stopping the screen `takeOver` first when
    /// it names one. `answer` comes once, unless `leave` is called before it.
    void enter(const QString& url, const QString& takeOver, Answer answer);
    /// Playback was paused or went on: told at once.
    void report();
    /// Playback is over; this screen is free.
    void leave();

signals:
    /// Another screen took this one's place.
    void takenOver(const halo::core::PlaybackNotice& notice);

private:
    void send(core::PlaybackState state, const QString& takeOver,
              core::Reply<core::PlaybackVerdict> reply);
    void follow(const core::PlaybackVerdict& verdict);
    void forget();

    AppData& data_;
    Now now_;
    /// The server's link that plays, or is asked about; empty for none.
    QString link_;
    /// Whether the server has let `link_` play.
    bool entered_ = false;
    quint64 generation_ = 0;
    QTimer reportTimer_;
};

}  // namespace halo::app
