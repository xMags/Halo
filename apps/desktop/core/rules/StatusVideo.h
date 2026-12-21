#pragma once

#include <QString>

#include <optional>

namespace halo::core {

/// Status videos: when a debrid add-on cannot hand over the real file (the
/// torrent is not cached yet, the download failed, the account hit a limit),
/// it answers the play link with a short clip that says so instead of an
/// error. A player would play that clip as if it were the title, so these
/// are recognised here and the app can say what is wrong itself.
///
/// The same rule as `packages/core/src/addon/statusVideo.ts`, held to
/// `packages/core/test/vectors/status-video.json`.

/// What the clip is about, as far as its link tells.
enum class StatusVideoKind { Downloading, Failed, Limit, Unknown };

/// Where a play link ended up after its redirects, and what the answer said.
struct PlaybackAnswer {
    /// The final URL, after redirects.
    QString url;
    /// The response's `Content-Type`, when it had one.
    std::optional<QString> contentType;
    /// The whole file's size in bytes, when the answer told it.
    std::optional<qint64> totalBytes;
};

/// No real title is this small; status clips are a few hundred kilobytes to
/// a few megabytes.
inline constexpr qint64 kStatusVideoMaxBytes = 8LL * 1024 * 1024;

/// The status clip this answer is, or nothing when it looks like the title.
/// `bySize` also treats any small video file as a status clip: right for an
/// add-on's streams, wrong for a link the viewer pasted, which may really be
/// a short clip. `declaredBytes` is the file size the add-on declared for the
/// stream (`behaviorHints.videoSize`): an answer of exactly that size is the
/// file it promised, however small, because a status clip never matches the
/// size of the file it stands in for.
[[nodiscard]] std::optional<StatusVideoKind> statusVideoKind(const PlaybackAnswer& answer,
                                                             bool bySize,
                                                             std::optional<qint64> declaredBytes);

/// The total size an answer reveals: from `Content-Range` (`bytes 0-0/N`)
/// for a 206, from `Content-Length` for a 200, never a ranged answer's own
/// length.
[[nodiscard]] std::optional<qint64> totalBytesOf(int status, const QString& contentRange,
                                                 const QString& contentLength);

/// What the player says in place of a status clip.
struct StatusVideoCopy {
    QString title;
    QString text;
};
[[nodiscard]] StatusVideoCopy statusVideoCopy(StatusVideoKind kind);

}  // namespace halo::core
