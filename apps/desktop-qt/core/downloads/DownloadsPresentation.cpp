#include "downloads/DownloadsPresentation.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>

namespace halo::core::downloads {

bool matchesFilter(Status status, DownloadFilter filter) {
    switch (filter) {
    case DownloadFilter::Active:
        return status != Status::Done;
    case DownloadFilter::Ready:
        return status == Status::Done;
    case DownloadFilter::Failed:
        return status == Status::Failed;
    case DownloadFilter::All:
        return true;
    }
    return true;
}

QList<int> filterCounts(const QList<Status>& statuses) {
    QList<int> counts{0, 0, 0, 0};
    for (const Status status : statuses) {
        ++counts[static_cast<qsizetype>(DownloadFilter::All)];
        if (matchesFilter(status, DownloadFilter::Active)) {
            ++counts[static_cast<qsizetype>(DownloadFilter::Active)];
        }
        if (matchesFilter(status, DownloadFilter::Ready)) {
            ++counts[static_cast<qsizetype>(DownloadFilter::Ready)];
        }
        if (matchesFilter(status, DownloadFilter::Failed)) {
            ++counts[static_cast<qsizetype>(DownloadFilter::Failed)];
        }
    }
    return counts;
}

QString noMatchesLine(DownloadFilter filter) {
    switch (filter) {
    case DownloadFilter::Active:
        return QCoreApplication::translate("Downloads", "No active transfers right now.");
    case DownloadFilter::Ready:
        return QCoreApplication::translate("Downloads", "No downloads are ready to watch yet.");
    case DownloadFilter::Failed:
        return QCoreApplication::translate("Downloads", "No failed transfers need attention.");
    case DownloadFilter::All:
        return QCoreApplication::translate("Downloads",
                                           "No downloads match this filter right now.");
    }
    return {};
}

std::optional<qint64> etaSeconds(quint64 totalBytes, quint64 downloadedBytes,
                                 quint64 bytesPerSecond) {
    if (totalBytes == 0 || bytesPerSecond == 0 || downloadedBytes >= totalBytes) {
        return std::nullopt;
    }
    const quint64 remaining = totalBytes - downloadedBytes;
    return static_cast<qint64>((remaining + bytesPerSecond - 1) / bytesPerSecond);
}

QString formatEta(qint64 seconds) {
    if (seconds < 60) {
        return QCoreApplication::translate("Downloads", "%1s left").arg(seconds);
    }
    const qint64 minutes = (seconds + 59) / 60;
    if (minutes < 60) {
        return QCoreApplication::translate("Downloads", "%1m left").arg(minutes);
    }
    return QCoreApplication::translate("Downloads", "%1h %2m left")
        .arg(minutes / 60)
        .arg(minutes % 60);
}

bool isMoving(Status status) {
    return status == Status::Queued || status == Status::Downloading;
}

bool isPausedAll(const QList<PausableTransfer>& transfers, const QSet<QString>& pausedByBulk) {
    if (pausedByBulk.isEmpty()) {
        return false;
    }
    bool tracked = false;
    for (const PausableTransfer& transfer : transfers) {
        if (isMoving(transfer.status)) {
            return false;
        }
        if (pausedByBulk.contains(transfer.jobId)) {
            tracked = true;
            if (transfer.status != Status::Paused) {
                return false;
            }
        }
    }
    return tracked;
}

PauseAllPlan planPauseAll(const QList<PausableTransfer>& transfers,
                          const QSet<QString>& pausedByBulk) {
    PauseAllPlan plan;
    for (const PausableTransfer& transfer : transfers) {
        if (isMoving(transfer.status)) {
            plan.pause.append(transfer.jobId);
            plan.remembered.insert(transfer.jobId);
        } else if (transfer.status == Status::Paused && pausedByBulk.contains(transfer.jobId)) {
            plan.remembered.insert(transfer.jobId);
        }
    }
    return plan;
}

QStringList planResumeAll(const QList<PausableTransfer>& transfers,
                          const QSet<QString>& pausedByBulk) {
    QStringList resume;
    for (const PausableTransfer& transfer : transfers) {
        if (transfer.status == Status::Paused && pausedByBulk.contains(transfer.jobId)) {
            resume.append(transfer.jobId);
        }
    }
    return resume;
}

}  // namespace halo::core::downloads
