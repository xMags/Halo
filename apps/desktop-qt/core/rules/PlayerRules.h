#pragma once

#include <QString>

#include <optional>

namespace halo::core {

/// The player's small decisions, as `apps/desktop/src/player/playerLogic.ts`
/// makes them: what kind of subtitle a track is and which appearance
/// controls can change it, and the quality medal for the decoded picture.

/// What kind of subtitle a track is, which decides which appearance controls
/// can change it.
enum class SubtitleFormat { Styled, Text, Bitmap, Unknown };

/// The format of a subtitle track from mpv's codec name; `Unknown` for none
/// selected, or a codec not reported yet.
[[nodiscard]] SubtitleFormat subtitleFormat(const QString& codec);

/// Which appearance controls do anything for the selected track.
struct SubtitleControls {
    /// The Track styling switch: only a track with a look of its own has one to keep.
    bool trackStyling = true;
    /// Font, outline and shadow.
    bool looks = true;
};

/// A picture track (PGS) takes no font, outline or shadow; a plain text track
/// has no look of its own to keep; a styled track that keeps its look ignores
/// font, outline and shadow. An unknown codec leaves everything usable.
[[nodiscard]] SubtitleControls subtitleControls(SubtitleFormat format, bool keepTrackStyling);

/// The line under Track styling, saying what the switch does for this track.
[[nodiscard]] QString trackStylingNote(SubtitleFormat format, bool keepTrackStyling);

/// The medal of a picture, in the source list's terms.
struct QualityMedal {
    QString plate;
    /// Empty for none.
    QString tag;
    /// `gold`, `silver`, `bronze` or `plain`.
    QString finish;
};

/// The decoded picture as mpv describes it.
struct DecodedPicture {
    int width = 0;
    int height = 0;
    /// mpv's `video-params/gamma`, such as `pq` or `hlg`.
    QString gamma;
    bool dolbyVision = false;
};

/// The medal for the decoded picture, classed by its pixel count so scope
/// framing keeps its tier (a 2.39:1 film at 4K is 3840x1600, which a height
/// rule would call 1080p). Dynamic range replaces the tier's tag, Dolby Vision
/// first. Nothing while there is no picture to describe.
[[nodiscard]] std::optional<QualityMedal> classifyVideoQuality(const DecodedPicture& picture);

}  // namespace halo::core
