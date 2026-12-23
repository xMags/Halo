#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>

#include <optional>

namespace halo::core {

// What a server says about playing through its own sources
// (`playbackRules` in `/capabilities`). The server words everything and
// decides everything; the app draws it, so a rule can change there without
// an app update.

/// The counter to show, such as "2 plays left today".
struct PlayMeter {
    QString text;
    /// A second line, such as when the counter starts again.
    QString detail;
    /// Drawn as a line filled by the share of `limit` that remains; no line
    /// at 0.
    int limit = 0;
    int remaining = 0;
    /// `normal`, `low` or `empty`; an unknown tone reads as `normal`.
    QString tone;

    friend bool operator==(const PlayMeter&, const PlayMeter&) = default;
};

/// A button on a notice that stops another screen and plays here instead.
struct TakeOver {
    QString label;
    QString screenId;

    friend bool operator==(const TakeOver&, const TakeOver&) = default;
};

/// Why something may not play now.
struct PlaybackNotice {
    /// `plays` or `screens`, for the picture beside the words.
    QString kind;
    QString title;
    QString text;
    /// For the button that stands where Play was, such as "Back at midnight".
    QString label;
    QList<TakeOver> takeOvers;

    friend bool operator==(const PlaybackNotice&, const PlaybackNotice&) = default;
};

/// The answer of `GET /allowance`.
struct Allowance {
    std::optional<PlayMeter> meter;
    /// Set when the title asked about cannot be played now.
    std::optional<PlaybackNotice> notice;
    /// When the counter next changes by itself, in epoch milliseconds.
    std::optional<qint64> refreshAt;

    friend bool operator==(const Allowance&, const Allowance&) = default;
};

enum class PlaybackState { Start, Playing, Paused, Stopped };

/// What `POST /playback` is told: the link about to open, or playing.
struct PlaybackReport {
    QString link;
    PlaybackState state = PlaybackState::Start;
    /// This device's name, shown on the account's other screens.
    QString device;
    /// The screen to stop so this one can play; empty for none.
    QString takeOver;
    double positionSec = 0.0;
};

struct PlaybackVerdict {
    bool allowed = true;
    std::optional<PlaybackNotice> notice;
    /// How often to report while playing; nothing when the server does not
    /// need to know.
    std::optional<int> reportEverySeconds;
};

/// Nothing when `value` is not a notice with a title. Buttons of a kind this
/// app does not know are left out.
[[nodiscard]] std::optional<PlaybackNotice> readPlaybackNotice(const QJsonValue& value);
[[nodiscard]] Allowance readAllowance(const QJsonObject& answer);
[[nodiscard]] PlaybackVerdict readPlaybackVerdict(const QJsonObject& answer);
[[nodiscard]] QJsonObject playbackReportBody(const PlaybackReport& report);

/// Whether `url` is one of the links the server itself plays through, which
/// all start with `playLinks`. An add-on's own link and a saved file are not.
[[nodiscard]] bool isServerPlayLink(const QString& url, const QString& playLinks);

/// `url` marked as a download, which takes no screen; any other link as it is.
[[nodiscard]] QString downloadLink(const QString& url, const QString& playLinks);

}  // namespace halo::core
