#pragma once

#include <QDateTime>
#include <QString>

#include <optional>

namespace halo::core::discord {

/// Discord Rich Presence: what to show for what is playing. The same policy as
/// the Tauri app's `discord.rs` and the native app's `DiscordPresence`, so
/// every client shows the same activity. Only display text and a public
/// poster URL ever cross into Discord: no stream URL, add-on, header or
/// server address.

/// Public identifiers; Rich Presence uses no Discord token or credential.
inline constexpr auto kApplicationId = "1544266293249712128";
/// The artwork uploaded to that application, shown when no poster is usable.
inline constexpr auto kArtworkKey = "halo";
/// Discord rejects activity strings longer than this many UTF-8 bytes.
inline constexpr int kMaximumTextBytes = 128;
/// While playing, an unchanged activity is re-sent this often so Discord's
/// timer does not drift from the real position.
inline constexpr int kRefreshSeconds = 15;

/// What is playing, as the player knows it.
struct PresenceMedia {
    QString title;
    QString showName;
    QString episodeLabel;
    QString mediaType;
    QString posterUrl;
};

/// The player's state at one moment. `fileSerial` is zero until mpv has
/// loaded the file; `seekSerial` changes whenever playback restarts at a new
/// position, which re-anchors Discord's timer.
struct PlaybackSnapshot {
    quint64 fileSerial = 0;
    quint64 seekSerial = 0;
    bool ended = false;
    bool buffering = false;
    bool paused = false;
    double positionSeconds = 0.0;
    double durationSeconds = 0.0;
    double speed = 1.0;
};

enum class PlaybackKind { Playing, Paused, Buffering };

struct Activity {
    QString details;
    QString state;
    QString artworkUrl;
    PlaybackKind playback = PlaybackKind::Playing;
    double positionSeconds = 0.0;
    double durationSeconds = 0.0;
    double playbackRate = 1.0;
    quint64 fileSerial = 0;
    quint64 seekSerial = 0;
    /// Seconds since the epoch when the snapshot was taken.
    qint64 capturedAt = 0;

    /// Whether two activities would look the same in Discord, ignoring when
    /// they were captured.
    [[nodiscard]] bool sameIdentity(const Activity& other) const;
};

/// What Discord should show for this moment of playback, or nothing when
/// nothing should be shown (no file yet, or playback ended). A film shows its
/// title and "Movie"; an episode shows the series and "S01E06 · Episode
/// title". Pausing and buffering are appended and stop the timer.
[[nodiscard]] std::optional<Activity> buildActivity(const PresenceMedia& media,
                                                    const PlaybackSnapshot& snapshot,
                                                    qint64 nowSeconds);

/// The poster, only when Discord can fetch it without learning anything about
/// the viewer's network: HTTPS, a public host, and no credentials, query or
/// fragment (add-on image URLs can carry tokens there). Empty otherwise.
[[nodiscard]] QString publicArtworkUrl(const QString& value);

/// The `SET_ACTIVITY` command for an activity, as one line of JSON.
[[nodiscard]] QString serializeSetActivity(const Activity& activity, qint64 processId);
/// The `SET_ACTIVITY` command that removes this process's activity.
[[nodiscard]] QString serializeClearActivity(qint64 processId);
/// The same command with the poster swapped for the Halo artwork, or with no
/// artwork at all when the Halo artwork was already the one Discord refused.
/// Empty when `payload` is not such a command.
[[nodiscard]] QString withFallbackArtwork(const QString& payload, qint64 processId);

}  // namespace halo::core::discord
