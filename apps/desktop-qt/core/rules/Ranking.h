#pragma once

#include "api/Types.h"
#include "rules/StreamInfo.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QString>

#include <optional>
#include <span>
#include <vector>

namespace halo::core {

/// Which source plays best on this device: the one rule every Halo client
/// and the Halo API order sources by. Pure, with no I/O, so the server's
/// ranking and a client's own ranking of the same streams cannot differ.
///
/// The old order (cached, then resolution, then the largest file) made the
/// best pick on a 4K title the heaviest remux, which stalls on an ordinary
/// line. This one still prefers a file that plays at once, but only ranks the
/// biggest picture first when the line can carry it and the screen can show
/// it.
///
/// The same rule as `packages/core/src/sources/ranking.ts`, held to
/// `packages/core/test/vectors/source-ranking.json`.

/// The line speed assumed before anything has measured it, in megabits per
/// second: an ordinary broadband line.
inline constexpr double kAssumedLineMbps = 40.0;
/// The share of the line a stream may use and still be called safe.
inline constexpr double kLineHeadroom = 0.7;
/// How far a picture may outgrow the screen before its extra lines count as
/// wasted.
inline constexpr double kScreenMargin = 1.25;
/// Bounds of a kept line reading, in megabits per second.
inline constexpr double kMinLineMbps = 0.5;
inline constexpr double kMaxLineMbps = 100'000.0;
/// Largest accepted ranking inputs; above is not a real device or title.
inline constexpr double kMaxScreenHeight = 100'000.0;
/// A week: longer than any title, short enough to reject nonsense.
inline constexpr double kMaxRuntimeSeconds = 604'800.0;

/// How a source sits on this device: it fits, its picture is far larger than
/// the screen, or it needs more than the line's safe share and may buffer. A
/// source whose bitrate is unknown fits.
enum class SourceFit { Fits, ExceedsScreen, OverBudget };

[[nodiscard]] QString fitName(SourceFit fit);

/// What the device says about itself; zero means unknown.
struct RankingDevice {
    double lineMbps = 0.0;
    double screenHeight = 0.0;
};

/// The facts of one source the rule reads.
struct RankableSource {
    /// True when already on the debrid; false and unknown rank the same.
    std::optional<bool> cached;
    std::optional<Quality> quality;
    std::optional<qint64> sizeBytes;
    /// Megabits per second the file needs; 0 when its size or runtime is unknown.
    double neededMbps = 0.0;
};

/// A source's place in the best-first order (0 is the pick) and its fit.
struct SourceRank {
    int rank = 0;
    SourceFit fit = SourceFit::Fits;

    friend bool operator==(const SourceRank&, const SourceRank&) = default;
};

/// The share of the line a source may need and still fit, in megabits per second.
[[nodiscard]] double budgetMbps(double lineMbps);

/// Megabits per second a file of this size needs to play at its runtime; 0
/// when either is unknown.
[[nodiscard]] double neededMbps(const std::optional<qint64>& sizeBytes, double runtimeSeconds);

[[nodiscard]] SourceFit sourceFit(const RankableSource& source, const RankingDevice& device);

/// Ranks sources best first for this device. The answer is in input order:
/// entry `i` says where source `i` ranks and how it fits. Full ties keep
/// their input order.
[[nodiscard]] std::vector<SourceRank> rankSources(std::span<const RankableSource> sources,
                                                  const RankingDevice& device);

/// The line speed to keep after a playback session, from the reading kept so
/// far and the session's peak. A faster peak is new evidence and replaces it.
/// A slower peak replaces it only when playback stalled for buffering, since
/// a file that never needed the full line says nothing about the line
/// getting slower. A session that measured nothing changes nothing, and "not
/// measured yet" (0) stays 0 rather than becoming the lower bound.
[[nodiscard]] double foldLineSpeed(double previousMbps, double sessionPeakMbps, bool stalled);

/// The ranking inputs as every caller must use them: anything missing, not a
/// finite number, negative or out of bounds is unknown (0); the line speed is
/// kept to two decimals and the others to whole numbers, so a value sent to
/// the server is always written in plain decimals and reads back the same.
[[nodiscard]] StreamRankingInput normalizeRankingInput(const StreamRankingInput& input);

/// Whether two ranking inputs would rank the same streams the same way.
[[nodiscard]] bool sameRankingInput(const StreamRankingInput& a, const StreamRankingInput& b);

/// The rule's facts of one stream, read from the add-on's text.
[[nodiscard]] RankableSource rankableStream(const QJsonObject& stream, double runtimeSeconds);

/// Annotates every stream of a streams answer with its `halo` rank and fit,
/// ranked across all the add-ons at once. Add-ons, their order and the order
/// of streams inside each stay as they were. Any `halo` a stream already
/// carried is replaced.
[[nodiscard]] QJsonObject rankStreamResults(QJsonObject result, const StreamRankingInput& input);

/// A `halo` annotation as a client may trust it: a whole, non-negative rank
/// and a known fit. Anything else (an older server sends none; a server is
/// still untrusted input) reads as nothing.
[[nodiscard]] std::optional<SourceRank> readSourceRank(const QJsonValue& value);

}  // namespace halo::core
