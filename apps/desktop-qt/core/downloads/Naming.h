#pragma once

#include "downloads/DownloadTypes.h"

#include <QString>

namespace halo::core::downloads {

/// Names for files the engine writes. Everything here is derived from
/// add-on-supplied text, so each value is reduced to a single safe file name
/// component before it reaches the filesystem. The same rules as
/// the retired Tauri client's `src-tauri/src/downloads/naming.rs`.

inline constexpr int kMaxStemChars = 80;
inline constexpr int kMaxLanguageChars = 24;
inline constexpr int kMaxFolderChars = 80;

/// True for exactly one ordinary path component: no separators, drive, root,
/// `.` or `..`.
[[nodiscard]] bool isSafeFileName(const QString& name);

/// `<release stem>-<source fingerprint>-<account>.<ext>`. The folder is
/// shared by every account on the device, so the name carries both the source
/// and the account. `attempt` above 1 adds a numeric suffix for the rare name
/// that is already taken. `releaseName` empty means none: the video id
/// stands in.
[[nodiscard]] QString downloadFileName(const QString& releaseName, const QString& videoId,
                                       const QString& sourceFingerprint, const QString& accountKey,
                                       int attempt);

/// A language code reduced to letters, digits, `-` and `_`, so it can sit in
/// a sidecar file name; `und` when nothing is left.
[[nodiscard]] QString safeLanguage(const QString& language);

/// The folder a new download gets inside the download folder: the show's name
/// for an episode, the title for a film, made safe for Windows (no reserved
/// characters or device names, no trailing dot or space, at most 80
/// characters; `:` reads as ` -`). Never empty, never a path.
[[nodiscard]] QString downloadFolderName(const QString& title);

/// The sidecar's extension, read from the URL path and ignoring any query or
/// fragment. Anything that is not a known subtitle format is saved as SRT.
[[nodiscard]] QString subtitleExtension(const QString& url);

/// The poster earlier builds saved beside a finished video: the video's path
/// without its extension, then `.poster.jpg`. Still shown when no art was
/// saved, and deleted with the video.
[[nodiscard]] QString posterSidecarPath(const QString& videoPath);

/// A picture saved beside a finished video, named as media centres expect:
/// the video's name without its extension, then `-clearlogo.png` or
/// `-fanart.jpg`. Deleted with the video.
[[nodiscard]] QString sidecarPath(const QString& videoPath, SidecarKind kind);

/// Whether a picture may be fetched from `url` to be saved: an HTTPS address
/// with a host, of a sane length.
[[nodiscard]] bool isSidecarSourceUrl(const QString& url);

}  // namespace halo::core::downloads
