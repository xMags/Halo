#pragma once

#include <QJsonObject>
#include <QString>

#include <array>

namespace halo::core {

/// The parts of the synced subtitle look that are more than a number: the
/// text colours offered, and how far the line may be raised. Read by the
/// player (mpv's options) and the Settings preview alike, so both draw the
/// same thing.

/// One text colour: its synced name and its RGB value.
struct SubtitleColor {
    const char* name;
    const char* hex;
};

/// White first: the default.
inline constexpr std::array<SubtitleColor, 3> kSubtitleColors{{
    {"white", "#FFFFFF"},
    {"yellow", "#FFE45C"},
    {"grey", "#C8C8C8"},
}};

/// The furthest the line is raised above its usual place, in percent of the
/// picture's height.
inline constexpr int kMaxSubtitleRaise = 30;

/// Index into `kSubtitleColors` of the synced `subtitleColor`; 0 when unset
/// or unknown.
[[nodiscard]] int subtitleColorIndex(const QJsonObject& settings);

/// The synced `subtitlePositionPercent`, within 0 .. `kMaxSubtitleRaise`.
[[nodiscard]] int subtitleRaise(const QJsonObject& settings);

/// The synced `subtitleBackground`: a dark box behind the text; off when unset.
[[nodiscard]] bool subtitleBackground(const QJsonObject& settings);

}  // namespace halo::core
