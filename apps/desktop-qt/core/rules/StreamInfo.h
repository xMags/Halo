#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <optional>

namespace halo::core {

/// Stremio's stream objects carry no structured technical metadata: add-ons
/// put it in free text (`name` is usually the add-on and a quality badge,
/// `title` the release file name and a line of emoji-decorated facts). Every
/// client that shows a useful source list therefore parses that text.
///
/// The rules are deliberately conservative: a token has to look unambiguous
/// to be claimed, and anything unrecognised is left out rather than guessed
/// at. A wrong badge is worse than a missing one.
///
/// The same rules as `packages/core/src/sources/streamInfo.ts`, held to
/// `packages/core/test/vectors/stream-info.json`.

/// Ordered best first; the order is the ranking weight.
enum class Quality { P2160, P1440, P1080, P720, P480, Sd };

/// `2160p`, `1440p`, `1080p`, `720p`, `480p` or `SD`: the names the parser
/// and the ranking rules share.
[[nodiscard]] QString qualityName(Quality quality);

struct StreamInfo {
    /// The release file name: the mono line that identifies the source.
    QString filename;
    std::optional<Quality> quality;
    /// `HDR10`, `DV`, `HLG` or `HDR`, when the release advertises one.
    std::optional<QString> dynamicRange;
    /// `HEVC 10-BIT`, `AV1`, `H.264`, ...
    std::optional<QString> codec;
    /// `ATMOS`, `DDP 5.1`, `DTS-HD`, `AAC`, ...
    std::optional<QString> audio;
    /// Whole bytes, from the behaviour hint when present, else parsed from
    /// the text.
    std::optional<qint64> sizeBytes;
    /// True when the add-on says the file is already on the person's debrid
    /// (no wait). Empty means the add-on did not say, which is not "no".
    std::optional<bool> cached;
    /// Upper-cased language tokens the release names, at most four.
    QStringList languages;
    /// The line shown under the file name (seeders, provider, ...).
    QString detail;
};

/// Reads a stream object (`name`, `title`, `description`,
/// `behaviorHints.filename` and `behaviorHints.videoSize`).
[[nodiscard]] StreamInfo parseStreamInfo(const QJsonObject& stream);

/// Whether the name came from the stream rather than the shared placeholder,
/// which identifies nothing and must never decide that two sources are the
/// same file.
[[nodiscard]] bool hasIdentifyingFilename(const StreamInfo& info);

/// The marketing tier a resolution belongs to: `4K`, `2K`, `FULL HD`, `HD`,
/// `SD`; an em dash when unknown.
[[nodiscard]] QString qualityTier(const std::optional<Quality>& quality);

/// Pixel dimensions for a known tier (`1920 × 1080`).
[[nodiscard]] std::optional<QString> qualityResolution(const std::optional<Quality>& quality);

/// Rank weight for a quality; unknown sorts below everything recognised.
[[nodiscard]] int qualityRank(const std::optional<Quality>& quality);

}  // namespace halo::core
