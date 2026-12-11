#include "downloads/DownloadsPresentation.h"

#include "browse/DetailFacts.h"
#include "rules/StreamInfo.h"
#include "subtitles/Languages.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QJsonObject>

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

namespace {

using Qt::Literals::StringLiterals::operator""_s;

QString tr(const char* text) {
    return QCoreApplication::translate("Downloads", text);
}

/// `12.3`: megabytes with one decimal.
QString megabytes(double value) {
    return QString::number(value, 'f', 1);
}

quint64 totalOf(const Record& record) {
    return record.totalBytes > 0 ? record.totalBytes : record.media.videoSize.value_or(0);
}

QString leadOf(const Record& record) {
    switch (record.status) {
    case Status::Failed:
        return failureMessage(record.failure.value_or(Failure::Unknown));
    case Status::Done:
        return tr("READY FOR OFFLINE PLAYBACK");
    case Status::Paused:
        return tr("PAUSED BY YOU");
    case Status::Queued:
        return tr("WAITING FOR THE CURRENT TRANSFER");
    case Status::Downloading:
        break;
    }
    return record.bytesPerSecond > 0
               ? formatDownloadBytes(static_cast<double>(record.bytesPerSecond)) + u"/s"_s
               : tr("WAITING");
}

QStringList transferMetaOf(const Record& record, quint64 total, double progress) {
    if (record.status == Status::Failed) {
        return {leadOf(record)};
    }
    QStringList parts =
        total > 0 ? QStringList{bytesOfTotal(record.downloadedBytes, total), percentText(progress)}
                  : QStringList{tr("%1 so far").arg(
                        formatDownloadBytes(static_cast<double>(record.downloadedBytes)))};
    if (record.status == Status::Downloading) {
        if (const auto eta = etaSeconds(total, record.downloadedBytes, record.bytesPerSecond)) {
            parts.append(formatEta(*eta));
        } else if (record.bytesPerSecond == 0) {
            parts.append(tr("Waiting for the source"));
        }
    } else if (record.status == Status::Paused) {
        parts.append(tr("Paused by you"));
    }
    return parts;
}

QString downloadedLineOf(const Record& record, quint64 total) {
    const bool done = record.status == Status::Done;
    if (total == 0) {
        return done ? tr("SIZE UNKNOWN")
                    : tr("SIZE UNKNOWN") + u" \u00b7 "_s +
                          formatDownloadBytes(static_cast<double>(record.downloadedBytes));
    }
    if (done) {
        return formatDownloadBytes(static_cast<double>(total));
    }
    return formatDownloadBytes(static_cast<double>(record.downloadedBytes)) + u" / "_s +
           formatDownloadBytes(static_cast<double>(total));
}

}  // namespace

QString formatDownloadBytes(double bytes) {
    if (!std::isfinite(bytes) || bytes <= 0) {
        return u"0 B"_s;
    }
    static const QStringList units{u"B"_s, u"KB"_s, u"MB"_s, u"GB"_s, u"TB"_s};
    const auto index = std::min(static_cast<qsizetype>(std::floor(std::log(bytes) / std::log(1024.0))),
                                units.size() - 1);
    const double scaled = bytes / std::pow(1024.0, static_cast<double>(index));
    return QString::number(scaled, 'f', index == 0 ? 0 : 1) + u' ' + units.at(index);
}

QString addedLabel(quint64 createdAtMilliseconds) {
    if (createdAtMilliseconds == 0) {
        return tr("ADDED UNKNOWN");
    }
    static const QStringList months{u"JAN"_s, u"FEB"_s, u"MAR"_s, u"APR"_s, u"MAY"_s, u"JUN"_s,
                                    u"JUL"_s, u"AUG"_s, u"SEP"_s, u"OCT"_s, u"NOV"_s, u"DEC"_s};
    const QDate date =
        QDateTime::fromMSecsSinceEpoch(static_cast<qint64>(createdAtMilliseconds)).date();
    return tr("ADDED %1 %2").arg(date.day(), 2, 10, QChar(u'0')).arg(months.at(date.month() - 1));
}

QString addedFact(const QString& label) {
    const QString prefix = tr("ADDED ");
    return label.startsWith(prefix) ? label.mid(prefix.size()) : label;
}

QString bytesOfTotal(quint64 done, quint64 total) {
    const QString doneText = formatDownloadBytes(static_cast<double>(done));
    const QString totalText = formatDownloadBytes(static_cast<double>(total));
    const QStringList doneParts = doneText.split(u' ');
    const QStringList totalParts = totalText.split(u' ');
    if (doneParts.size() == 2 && totalParts.size() == 2 && doneParts[1] == totalParts[1]) {
        return tr("%1 of %2").arg(doneParts[0], totalText);
    }
    return tr("%1 of %2").arg(doneText, totalText);
}

QString percentText(double progress) {
    return QString::number(std::lround(progress * 100)) + u'%';
}

DownloadRow rowOf(const Record& record) {
    const Media& media = record.media;
    const quint64 total = totalOf(record);
    QJsonObject hints{{u"filename"_s, record.fileName}};
    if (total > 0) {
        hints.insert(u"videoSize"_s, static_cast<double>(total));
    }
    const StreamInfo info = parseStreamInfo(QJsonObject{
        {u"name"_s, media.streamName.value_or(QString())},
        {u"title"_s, media.streamTitle.value_or(QString())},
        {u"behaviorHints"_s, hints},
    });
    DownloadRow row;
    row.id = record.jobId;
    row.status = record.status;
    row.medal = halo::core::medalFor(info.quality, info.dynamicRange);
    row.name = media.showName.value_or(media.title);
    const QString sub = media.showName.has_value() ? media.title : record.fileName;
    row.sub = sub == row.name ? QString() : sub;
    row.episodeLabel = media.showName.has_value() ? episodeLabel(media.episodeLabel.value_or(QString())) : QString();
    const bool newSource = record.status == Status::Failed &&
                           requiresNewSource(record.failure.value_or(Failure::Unknown));
    const bool retryable = record.status == Status::Failed && !newSource;
    row.progress = record.status == Status::Done
                       ? 1.0
                       : (total > 0 ? std::min(1.0, static_cast<double>(record.downloadedBytes) /
                                                        static_cast<double>(total))
                                    : 0.0);
    row.downloadedLine = downloadedLineOf(record, total);
    row.tag = episodeLabel(media.episodeLabel.value_or(QString()));
    if (row.tag.isEmpty()) {
        row.tag = media.mediaType.isEmpty() ? u"VIDEO"_s : media.mediaType.toUpper();
    }
    row.lead = leadOf(record);
    row.tone = record.status == Status::Paused
                   ? RowTone::Caution
                   : (record.status == Status::Failed ? RowTone::Critical : RowTone::Normal);
    row.transferMeta = transferMetaOf(record, total, row.progress);
    row.cardSub = media.showName.has_value() ? row.sub : QString();
    const QString language = record.subtitleLang.value_or(QString());
    QStringList cardMeta;
    if (info.codec.has_value()) {
        cardMeta.append(*info.codec);
    }
    cardMeta.append(row.downloadedLine);
    cardMeta.append(language.isEmpty() ? tr("NO SUBS") : language.toUpper());
    row.cardMeta = cardMeta.join(u" \u00b7 "_s);
    if (info.quality.has_value()) {
        row.qualityBadge = row.medal.tag.has_value() ? row.medal.plate + u' ' + *row.medal.tag
                                                     : row.medal.plate;
        row.qualityGold = row.medal.finish == halo::core::MedalFinish::Gold;
    }
    QStringList quality;
    if (info.quality.has_value()) {
        quality.append(qualityName(*info.quality));
    }
    if (info.codec.has_value()) {
        quality.append(*info.codec);
    }
    row.qualityLine = quality.isEmpty() ? u"UNKNOWN"_s : quality.join(u" \u00b7 "_s);
    row.subs = language.isEmpty() ? tr("None") : languageLabel(language);
    row.addedLabel = addedLabel(record.createdAt);
    row.fileName = record.fileName;
    row.rowArtwork = media.landscapeArtwork.value_or(media.poster.value_or(QString()));
    row.requiresNewSource = newSource;
    row.canPause = record.status == Status::Downloading || record.status == Status::Queued;
    row.canResume = record.status == Status::Paused || retryable;
    row.canRetry = retryable;
    return row;
}

QString summaryLine(const QList<DownloadRow>& rows) {
    const auto count = [&rows](Status status) {
        return std::ranges::count_if(rows, [status](const DownloadRow& row) { return row.status == status; });
    };
    const std::pair<qsizetype, QString> parts[] = {
        {count(Status::Downloading), tr("downloading")},
        {count(Status::Queued), tr("waiting")},
        {count(Status::Paused), tr("paused")},
        {count(Status::Failed), tr("failed")},
        {count(Status::Done), tr("ready")},
    };
    QStringList shown;
    for (const auto& [value, label] : parts) {
        if (value > 0) {
            shown.append(QString::number(value) + u' ' + label);
        }
    }
    return shown.join(u" \u00b7 "_s);
}

QString readyHeadline(int count, quint64 bytes) {
    return QString::number(count) + u" \u00b7 "_s + formatDownloadBytes(static_cast<double>(bytes));
}

double aggregateRate(const QList<Record>& records) {
    double total = 0.0;
    for (const Record& record : records) {
        // A rate is only news while the transfer runs.
        if (record.status == Status::Downloading) {
            total += static_cast<double>(record.bytesPerSecond);
        }
    }
    return total / (1024.0 * 1024.0);
}

int activeCount(const QList<Record>& records) {
    return static_cast<int>(std::ranges::count_if(records, [](const Record& record) {
        return record.status == Status::Queued || record.status == Status::Downloading;
    }));
}

RateFigure rateFigure(double megabytesPerSecond, bool pausedAll) {
    if (pausedAll) {
        return {tr("PAUSED"), {}};
    }
    return {megabytes(megabytesPerSecond), u"MB/s"_s};
}

QList<double> pushThroughputSample(QList<double> samples, double value) {
    samples.append(std::isfinite(value) && value > 0 ? value : 0.0);
    while (samples.size() > kThroughputSlots) {
        samples.removeFirst();
    }
    return samples;
}

QList<ChartBar> chartBars(const QList<double>& throughput) {
    const QList<double> taken = throughput.mid(std::max<qsizetype>(0, throughput.size() - kThroughputSlots));
    QList<double> samples(kThroughputSlots - taken.size(), 0.0);
    samples.append(taken);
    double peak = 0.0;
    for (const double value : samples) {
        peak = std::max(peak, value);
    }
    constexpr int kLitBars = 4;
    QList<ChartBar> bars;
    bars.reserve(kThroughputSlots);
    for (qsizetype index = 0; index < samples.size(); ++index) {
        const double share =
            peak > 0 ? std::min(1.0, std::max(0.0, samples.at(index)) / peak) * kChartCeiling : 0.0;
        const bool lit = index >= kThroughputSlots - kLitBars;
        bars.append({std::max(kChartFloor, share),
                     lit ? 1.0 : 0.35 + (static_cast<double>(index) / kThroughputSlots) * 0.45});
    }
    return bars;
}

QString peakText(const QList<double>& throughput) {
    double peak = 0.0;
    for (const double value : throughput) {
        peak = std::max(peak, value);
    }
    return tr("PEAK %1 MB/S").arg(megabytes(peak));
}

StorageFigures storageFigures(const QList<Record>& records, std::optional<quint64> freeBytes) {
    StorageFigures figures;
    for (const Record& record : records) {
        if (record.status == Status::Done) {
            figures.storedBytes += record.totalBytes > 0 ? record.totalBytes : record.downloadedBytes;
        } else {
            figures.inFlightBytes += record.downloadedBytes;
        }
    }
    figures.freeBytes = freeBytes;
    const auto total =
        static_cast<double>(figures.storedBytes + figures.inFlightBytes + freeBytes.value_or(0));
    if (total > 0) {
        figures.usedFraction =
            static_cast<double>(figures.storedBytes + figures.inFlightBytes) / total;
        figures.storedFraction = static_cast<double>(figures.storedBytes) / total;
    }
    return figures;
}

QString freeLine(std::optional<quint64> freeBytes) {
    return freeBytes.has_value()
               ? tr("%1 free").arg(formatDownloadBytes(static_cast<double>(*freeBytes)))
               : tr("free space unknown");
}

SplitBytes splitBytes(double bytes) {
    const QStringList parts = formatDownloadBytes(bytes).split(u' ');
    return {parts.value(0, u"0"_s), parts.value(1, u"B"_s)};
}

}  // namespace halo::core::downloads
