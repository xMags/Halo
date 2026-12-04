#pragma once

#include "rules/Ranking.h"
#include "rules/StreamInfo.h"

#include <QList>
#include <QString>
#include <QStringList>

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

/// A quality as a medal: the resolution on the plate (`Other` when it is not
/// known), the dynamic range or else the tier as its tag, and the tier's metal.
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

/// One fact in a source's details: a short label, then what the release says.
struct DetailRow {
    QString label;
    QString value;

    friend bool operator==(const DetailRow&, const DetailRow&) = default;
};

/// How much of the line a source asks for.
struct Bandwidth {
    QString label;
    QString note;
    double fraction = 0.0;
};

/// A source's details as a short list. A fact the release does not name is
/// left out rather than spelled out as "not listed", so the list is only as
/// long as what is known. The same words as the Tauri sheet's
/// `detailsFor`.
struct SourceDetails {
    QList<DetailRow> rows;
    QString provider;
    /// `Cached`, `Caching now`, `Not cached`, or empty when the add-on did not say.
    QString cacheLabel;
    bool cacheGood = false;
    /// Nothing when the size or runtime is missing, so nothing could be measured.
    std::optional<Bandwidth> bandwidth;
};

/// `subtitleLanguages` are the codes the add-on lists for the stream;
/// `neededMbps` is zero when size or runtime is unknown; `lineMbps` is zero
/// when the line was never measured.
[[nodiscard]] SourceDetails detailsFor(const StreamInfo& info, const QStringList& subtitleLanguages,
                                       const QString& provider, double neededMbps, double lineMbps);

/// A language's name from the three-letter or two-letter tag add-ons send; the
/// code itself when it is not a tag in the table.
[[nodiscard]] QString languageName(const QString& code);

}  // namespace halo::core
