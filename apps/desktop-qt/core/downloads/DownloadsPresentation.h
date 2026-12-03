#pragma once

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

}  // namespace halo::core::downloads
