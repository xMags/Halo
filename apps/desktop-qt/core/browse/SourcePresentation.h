#pragma once

#include "rules/Ranking.h"
#include "rules/StreamInfo.h"

#include <QString>

#include <optional>

namespace halo::core {

/// How the sources sheet talks about a source: the same words as the native
/// WinUI app's `SourcePresentation`, so both desktop clients print the same
/// text for the same stream. Pure functions over parsed fields.

/// The parser's placeholder for anything it could not identify; the sheet
/// leaves it out rather than guess.
inline const QString kNotParsed = QStringLiteral("UNKNOWN");

/// How the sheet talks about picture: coarser than the parsed resolution.
enum class QualityTier { UltraHd = 0, FullHd = 1, Hd = 2, Lower = 3 };

/// The only thing a viewer has to decide between.
enum class StartSpeed { Immediate = 0, ShortWait = 1, NeedsDownload = 2 };

enum class SourceStatus { Instant, Caching, Uncached, Unknown };

enum class MedalFinish { Gold, Silver, Bronze, Plain };

struct Medal {
    QString plate;
    std::optional<QString> tag;
    MedalFinish finish = MedalFinish::Plain;

    friend bool operator==(const Medal&, const Medal&) = default;
};

[[nodiscard]] QualityTier tierOf(const std::optional<Quality>& quality);
[[nodiscard]] QString tierLabel(QualityTier tier);

/// A quality as a medal: the resolution on the plate, the dynamic range or
/// else the tier as its tag, and the tier's metal.
[[nodiscard]] Medal medalFor(const std::optional<Quality>& quality,
                             const std::optional<QString>& dynamicRange);
[[nodiscard]] QString finishName(MedalFinish finish);

[[nodiscard]] SourceStatus statusOf(const StreamInfo& info);
[[nodiscard]] StartSpeed speedOf(SourceStatus status);
[[nodiscard]] QString statusLabel(SourceStatus status);

/// `8.42 GB`: binary gigabytes, two decimals below ten and one above;
/// `UNKNOWN` when the size is not known.
[[nodiscard]] QString formatStreamSize(const std::optional<qint64>& bytes);

/// Said only of a source that needs more than the line's safe share.
[[nodiscard]] QString bitrateWarning(SourceFit fit);

/// The one mono line a card prints beside its medal: codec, sound and size,
/// each left out when the release did not name it.
[[nodiscard]] QString metaLine(const StreamInfo& info);

/// An add-on's name as it may be shown: control characters, links and long
/// opaque tokens (a key) turn it into `An addon`.
[[nodiscard]] QString sanitizeAddonName(const std::optional<QString>& name);

}  // namespace halo::core
