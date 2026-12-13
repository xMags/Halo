#pragma once

#include "browse/SourcePresentation.h"
#include "downloads/DownloadTypes.h"

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <optional>

namespace halo::core::downloads {

/// What the Downloads page says and gates, as pure rules so the page only lays
/// them out. The same rules as `downloadsPresentation.ts` and
/// `downloadsLogic.ts`.

enum class DownloadFilter { All, Active, Ready, Failed };

/// Active is everything not yet on disk, failed transfers included.
[[nodiscard]] bool matchesFilter(Status status, DownloadFilter filter);

/// How many downloads each filter shows, indexed by `DownloadFilter`.
[[nodiscard]] QList<int> filterCounts(const QList<Status>& statuses);

/// What the page says when a filter shows nothing.
[[nodiscard]] QString noMatchesLine(DownloadFilter filter);

/// Seconds until a transfer is done at its current rate; nothing when the size
/// or the rate is not known, or nothing is left.
[[nodiscard]] std::optional<qint64> etaSeconds(quint64 totalBytes, quint64 downloadedBytes,
                                               quint64 bytesPerSecond);

/// `45s left`, `12m left`, `1h 5m left`.
[[nodiscard]] QString formatEta(qint64 seconds);

/// A transfer's id and where it is, for the bulk actions.
struct PausableTransfer {
    QString jobId;
    Status status = Status::Queued;
};

/// Queued counts as moving: it starts on its own.
[[nodiscard]] bool isMoving(Status status);

/// Every transfer that was moving is now stopped, and the ones this page
/// stopped are still the ones stopped by it: the page's "Resume all" label.
[[nodiscard]] bool isPausedAll(const QList<PausableTransfer>& transfers,
                               const QSet<QString>& pausedByBulk);

struct PauseAllPlan {
    QStringList pause;
    QSet<QString> remembered;
};

/// What "Pause all" stops, and which ids it remembers. The remembered set is
/// what keeps "Resume all" from restarting a transfer the viewer paused alone;
/// ids already paused by an earlier bulk pause stay remembered.
[[nodiscard]] PauseAllPlan planPauseAll(const QList<PausableTransfer>& transfers,
                                        const QSet<QString>& pausedByBulk);

/// The transfers "Resume all" restarts: only those the bulk pause stopped.
[[nodiscard]] QStringList planResumeAll(const QList<PausableTransfer>& transfers,
                                        const QSet<QString>& pausedByBulk);

/// `4.0 GB`: binary units, one decimal from KB up; `0 B` for nothing.
[[nodiscard]] QString formatDownloadBytes(double bytes);

/// `ADDED 05 SEP`, in local time; `ADDED UNKNOWN` without a time.
[[nodiscard]] QString addedLabel(quint64 createdAtMilliseconds);
/// `05 SEP` from `ADDED 05 SEP`, for a fact row that names it already.
[[nodiscard]] QString addedFact(const QString& label);
/// `1.0 of 4.0 GB`, the unit said once when both halves share it.
[[nodiscard]] QString bytesOfTotal(quint64 done, quint64 total);
/// `25%`.
[[nodiscard]] QString percentText(double progress);

enum class RowTone { Normal, Caution, Critical };

/// What the page prints for one download (`rowOf` in downloadsPresentation.ts).
struct DownloadRow {
    QString id;
    /// `S01E02`, else the kind in capitals (`MOVIE`).
    QString tag;
    /// An episode's label, only when it belongs to a show.
    QString episodeLabel;
    QString name;
    /// The episode's name, or the file's; empty when it repeats the name.
    QString sub;
    Status status = Status::Queued;
    double progress = 0.0;
    QString lead;
    RowTone tone = RowTone::Normal;
    QString downloadedLine;
    QStringList transferMeta;
    QString cardSub;
    QString cardMeta;
    /// `4K HDR`; empty when the release name states no quality.
    QString qualityBadge;
    bool qualityGold = false;
    halo::core::Medal medal;
    QString qualityLine;
    /// The subtitle's language, `None` without one.
    QString subs;
    QString addedLabel;
    QString fileName;
    QString rowArtwork;
    bool requiresNewSource = false;
    bool canPause = false;
    bool canResume = false;
    bool canRetry = false;
};

[[nodiscard]] DownloadRow rowOf(const Record& record);

/// `1 downloading · 1 waiting · 3 ready`: every state there is, in order.
[[nodiscard]] QString summaryLine(const QList<DownloadRow>& rows);
/// `3 · 53.4 GB`.
[[nodiscard]] QString readyHeadline(int count, quint64 bytes);

/// The rates of the transfers that are downloading, together, in megabytes per second.
[[nodiscard]] double aggregateRate(const QList<Record>& records);
/// Transfers that are queued or moving.
[[nodiscard]] int activeCount(const QList<Record>& records);

struct RateFigure {
    QString value;
    QString unit;

    friend bool operator==(const RateFigure&, const RateFigure&) = default;
};
[[nodiscard]] RateFigure rateFigure(double megabytesPerSecond, bool pausedAll);

/// The chart's bars, which together cover one rolling minute.
inline constexpr int kThroughputSlots = 28;
inline constexpr int kThroughputSampleMilliseconds = 60'000 / kThroughputSlots;
/// The shortest and tallest a bar is drawn, as a share of the strip.
inline constexpr double kChartFloor = 0.04;
inline constexpr double kChartCeiling = 0.88;

struct ChartBar {
    double fraction = 0.0;
    double opacity = 0.0;
};

/// Appends a sample (megabytes per second), dropping the oldest past 28.
[[nodiscard]] QList<double> pushThroughputSample(QList<double> samples, double value);
/// 28 bars against the window's peak, floored, the newest four lit.
[[nodiscard]] QList<ChartBar> chartBars(const QList<double>& throughput);
/// `PEAK 3.3 MB/S`.
[[nodiscard]] QString peakText(const QList<double>& throughput);

struct StorageFigures {
    quint64 storedBytes = 0;
    quint64 inFlightBytes = 0;
    std::optional<quint64> freeBytes;
    double usedFraction = 0.0;
    double storedFraction = 0.0;
};
/// Finished files count by their agreed size, transfers by what has arrived.
[[nodiscard]] StorageFigures storageFigures(const QList<Record>& records,
                                            std::optional<quint64> freeBytes);
/// `1.0 GB free`, or `free space unknown`.
[[nodiscard]] QString freeLine(std::optional<quint64> freeBytes);

struct SplitBytes {
    QString value;
    QString unit;

    friend bool operator==(const SplitBytes&, const SplitBytes&) = default;
};
[[nodiscard]] SplitBytes splitBytes(double bytes);

}  // namespace halo::core::downloads
