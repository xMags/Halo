#include "downloads/DownloadAttention.h"
#include "downloads/DownloadsPresentation.h"

#include <QDateTime>
#include <QTest>

#include <cmath>

using namespace halo::core::downloads;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

constexpr quint64 kGiB = 1024ULL * 1024 * 1024;
constexpr quint64 kMiB = 1024ULL * 1024;

/// The Tauri tests' `view()`: a Breaking Bad episode, a quarter in.
Record view() {
    Record record;
    record.jobId = u"job"_s;
    record.media.videoId = u"tt1:1:2"_s;
    record.media.itemId = u"tt1"_s;
    record.media.mediaType = u"series"_s;
    record.media.metaId = u"tt1"_s;
    record.media.title = u"Cat\u2019s in the Bag"_s;
    record.media.showName = u"Breaking Bad"_s;
    record.media.episodeLabel = u"S01E02"_s;
    record.media.poster = u"https://img.test/poster.jpg"_s;
    record.media.streamName = u"AcmeStreams 4K"_s;
    record.media.streamTitle = u"Breaking.Bad.S01E02.2160p.HDR.HEVC"_s;
    record.fileName = u"Breaking.Bad.S01E02-0123456789ab-fedcba98.mkv"_s;
    record.status = Status::Downloading;
    record.totalBytes = 4 * kGiB;
    record.downloadedBytes = kGiB;
    record.bytesPerSecond = 12 * kMiB;
    record.createdAt = static_cast<quint64>(
        QDateTime(QDate(2026, 9, 5), QTime(12, 0)).toMSecsSinceEpoch());
    return record;
}

Record withStatus(Status status, std::optional<Failure> failure = std::nullopt) {
    Record record = view();
    record.status = status;
    record.failure = failure;
    return record;
}

Record sized(const QString& job, Status status, quint64 done, quint64 total) {
    Record record = withStatus(status);
    record.jobId = job;
    record.downloadedBytes = done;
    record.totalBytes = total;
    return record;
}

}  // namespace

class DownloadsPresentationTest : public QObject {
    Q_OBJECT

private slots:
    // The taskbar button: running work wins over paused, paused over failed,
    // and the bar is the bytes of the downloads its state is about.
    void theTaskbarShowsTheWorkStillToCome() {
        QCOMPARE(summarizeTaskbarProgress({}), TaskbarProgress{});
        QCOMPARE(summarizeTaskbarProgress({sized(u"a"_s, Status::Done, 10, 10)}),
                 TaskbarProgress{});
        const QList<Record> mixed{
            sized(u"a"_s, Status::Downloading, 30, 100),
            sized(u"b"_s, Status::Paused, 10, 100),
            sized(u"c"_s, Status::Failed, 5, 100),
            sized(u"d"_s, Status::Done, 50, 50),
        };
        QCOMPARE(summarizeTaskbarProgress(mixed), (TaskbarProgress{TaskbarState::Normal, 40, 200}));
        QCOMPARE(summarizeTaskbarProgress({sized(u"b"_s, Status::Paused, 10, 100),
                                           sized(u"c"_s, Status::Failed, 5, 100)}),
                 (TaskbarProgress{TaskbarState::Paused, 10, 100}));
        QCOMPARE(summarizeTaskbarProgress({sized(u"c"_s, Status::Failed, 5, 100)}),
                 (TaskbarProgress{TaskbarState::Error, 5, 100}));
        QCOMPARE(summarizeTaskbarProgress({sized(u"a"_s, Status::Queued, 0, 0)}),
                 (TaskbarProgress{TaskbarState::Indeterminate, 0, 0}));
        // Paused with no size shows full in its colour, not nothing.
        QCOMPARE(summarizeTaskbarProgress({sized(u"a"_s, Status::Paused, 0, 0)}),
                 (TaskbarProgress{TaskbarState::Paused, 1, 1}));
        Record leaving = sized(u"a"_s, Status::Downloading, 30, 100);
        leaving.pendingDeletion = true;
        QCOMPARE(summarizeTaskbarProgress({leaving}), TaskbarProgress{});
    }

    // Only a download seen unfinished first announces itself, and only once.
    void onlyADownloadSeenUnfinishedAnnouncesThatItFinished() {
        QSet<QString> unfinished;
        QList<Record> start{sized(u"old"_s, Status::Done, 1, 1),
                            sized(u"run"_s, Status::Downloading, 1, 2)};
        QVERIFY(takeNewlyFinished(start, unfinished).isEmpty());
        QCOMPARE(unfinished, QSet<QString>{u"run"_s});
        start[1].status = Status::Done;
        QCOMPARE(takeNewlyFinished(start, unfinished), QStringList{u"run"_s});
        QVERIFY(takeNewlyFinished(start, unfinished).isEmpty());
        // A list that arrives already done (another account's) says nothing.
        QVERIFY(takeNewlyFinished({sized(u"other"_s, Status::Done, 1, 1)}, unfinished).isEmpty());
    }

    // A finished file that went missing and then came back finished long
    // ago: it is not announced again.
    void aFinishedFileFoundAgainIsNotAnnouncedAgain() {
        QSet<QString> unfinished;
        Record film = sized(u"film"_s, Status::Done, 1, 1);
        QVERIFY(takeNewlyFinished({film}, unfinished).isEmpty());
        film.status = Status::Failed;
        film.failure = Failure::MissingFile;
        QVERIFY(takeNewlyFinished({film}, unfinished).isEmpty());
        QVERIFY(unfinished.isEmpty());
        film.status = Status::Done;
        film.failure.reset();
        QVERIFY(takeNewlyFinished({film}, unfinished).isEmpty());
        // Any other failure was never finished: its retry still announces.
        Record retried = sized(u"retried"_s, Status::Failed, 1, 2);
        retried.failure = Failure::Network;
        QVERIFY(takeNewlyFinished({retried}, unfinished).isEmpty());
        retried.status = Status::Done;
        QCOMPARE(takeNewlyFinished({retried}, unfinished), QStringList{u"retried"_s});
    }

    // The title cannot change the notification's shape, and a click comes
    // back as the job it was about.
    void theReadyToWatchNotificationCarriesItsJobSafely() {
        const QString xml = readyToWatchToastXml(u"Tom & Jerry <\"Live\">"_s, u"job one&x=y"_s);
        QVERIFY(xml.contains(u"Tom &amp; Jerry &lt;&quot;Live&quot;&gt;"_s));
        QVERIFY(xml.contains(u"<toast launch=\"action=open&amp;job=job%0020one%0026x%003Dy\">"_s));
        QVERIFY(xml.contains(
            u"content=\"Play\" activationType=\"foreground\" arguments=\"action=play&amp;job=job%0020one%0026x%003Dy\""_s));
        QVERIFY(readyToWatchToastXml({}, u"a"_s).contains(u"<text>A download has finished.</text>"_s));
        Record episode = view();
        episode.media.showName = u"Breaking Bad"_s;
        episode.media.title = u"Pilot"_s;
        QCOMPARE(notificationTitle(episode), u"Breaking Bad - Pilot"_s);
        episode.media.title = u"Breaking Bad"_s;
        QCOMPARE(notificationTitle(episode), u"Breaking Bad"_s);
        episode.media.title.clear();
        QCOMPARE(notificationTitle(episode), u"Breaking Bad"_s);

        QCOMPARE(parseToastArguments(u"action=play&job=job%0020one%0026x%003Dy"_s),
                 std::optional(ToastAnswer{true, u"job one&x=y"_s}));
        QCOMPARE(parseToastArguments(u"action=open&job=abc-123"_s),
                 std::optional(ToastAnswer{false, u"abc-123"_s}));
        QVERIFY(!parseToastArguments(u"action=delete&job=a"_s));
        QVERIFY(!parseToastArguments(QString()));
        QVERIFY(!parseToastArguments(u"action=play&job=a%00"_s));
        QVERIFY(!parseToastArguments(u"action=play&job=a&b"_s));
        QVERIFY(!parseToastArguments(u"action=play&job=%00ZZ"_s));
    }

    void aDownloadingEpisodeRowReadsLikeTheNativeRow() {
        const DownloadRow row = rowOf(view());
        QCOMPARE(row.tag, u"S1 E2"_s);
        QCOMPARE(row.name, u"Breaking Bad"_s);
        QCOMPARE(row.sub, u"Cat\u2019s in the Bag"_s);
        QCOMPARE(row.lead, u"12.0 MB/s"_s);
        QCOMPARE(row.tone, RowTone::Normal);
        QCOMPARE(row.downloadedLine, u"1.0 GB / 4.0 GB"_s);
        QCOMPARE(row.progress, 0.25);
        QCOMPARE(row.medal, (halo::core::Medal{u"4K"_s, u"HDR"_s, halo::core::MedalFinish::Gold}));
        QCOMPARE(row.subs, u"None"_s);
        QCOMPARE(row.transferMeta, (QStringList{u"1.0 of 4.0 GB"_s, u"25%"_s, u"5m left"_s}));
        QCOMPARE(row.addedLabel, u"ADDED 05 SEP"_s);
        QCOMPARE(addedFact(row.addedLabel), u"05 SEP"_s);
        QVERIFY(row.canPause);
        QVERIFY(!row.canResume);
    }

    void aMovieRowTagsItsTypeAndDropsARepeatedSubLine() {
        Record record = view();
        record.fileName = u"Heat"_s;
        record.media.mediaType = u"movie"_s;
        record.media.showName.reset();
        record.media.episodeLabel.reset();
        record.media.title = u"Heat"_s;
        const DownloadRow row = rowOf(record);
        QCOMPARE(row.tag, u"MOVIE"_s);
        QCOMPARE(row.name, u"Heat"_s);
        QCOMPARE(row.sub, QString());
        QCOMPARE(row.episodeLabel, QString());
        QCOMPARE(row.cardSub, QString());
    }

    void aReadyEpisodeCardNamesItsQualitySizeAndSubtitle() {
        Record record = withStatus(Status::Done);
        record.downloadedBytes = 4 * kGiB;
        record.subtitleLang = u"eng"_s;
        const DownloadRow row = rowOf(record);
        QCOMPARE(row.cardSub, u"Cat\u2019s in the Bag"_s);
        QCOMPARE(row.episodeLabel, u"S1 E2"_s);
        QCOMPARE(row.cardMeta, u"HEVC \u00b7 4.0 GB \u00b7 ENG"_s);
        QCOMPARE(row.qualityBadge, u"4K HDR"_s);
        QVERIFY(row.qualityGold);
        QCOMPARE(row.subs, u"English"_s);
    }

    void aCardLeavesOutWhatTheReleaseNameDidNotState() {
        Record record = withStatus(Status::Done);
        record.fileName = u"video.mkv"_s;
        record.media.streamName = u"Addon"_s;
        record.media.streamTitle = u"Some upload"_s;
        const DownloadRow row = rowOf(record);
        QCOMPARE(row.qualityBadge, QString());
        QCOMPARE(row.cardMeta, u"4.0 GB \u00b7 NO SUBS"_s);
    }

    void theQueueLineSaysWhyATransferIsNotMoving() {
        QCOMPARE(rowOf(withStatus(Status::Paused)).transferMeta,
                 (QStringList{u"1.0 of 4.0 GB"_s, u"25%"_s, u"Paused by you"_s}));
        Record stalled = view();
        stalled.bytesPerSecond = 0;
        QCOMPARE(rowOf(stalled).transferMeta,
                 (QStringList{u"1.0 of 4.0 GB"_s, u"25%"_s, u"Waiting for the source"_s}));
        QCOMPARE(rowOf(withStatus(Status::Failed, Failure::Network)).transferMeta,
                 (QStringList{
                     u"The download could not continue after repeated network failures."_s}));
        Record unknown = view();
        unknown.totalBytes = 0;
        QCOMPARE(rowOf(unknown).transferMeta, (QStringList{u"1.0 GB so far"_s}));
        QCOMPARE(bytesOfTotal(512 * kMiB, 4 * kGiB), u"512.0 MB of 4.0 GB"_s);
    }

    void statesChooseTheLeadLineAndItsTone() {
        Record stalled = view();
        stalled.bytesPerSecond = 0;
        QCOMPARE(rowOf(stalled).lead, u"WAITING"_s);
        QCOMPARE(rowOf(withStatus(Status::Queued)).lead, u"WAITING FOR THE CURRENT TRANSFER"_s);
        const DownloadRow paused = rowOf(withStatus(Status::Paused));
        QCOMPARE(paused.lead, u"PAUSED BY YOU"_s);
        QCOMPARE(paused.tone, RowTone::Caution);
        const DownloadRow failed = rowOf(withStatus(Status::Failed, Failure::Network));
        QCOMPARE(failed.tone, RowTone::Critical);
        QCOMPARE(rowOf(withStatus(Status::Done)).lead, u"READY FOR OFFLINE PLAYBACK"_s);
    }

    void theSpeedCountsOnlyTransfersThatAreDownloading() {
        Record moving = withStatus(Status::Downloading);
        moving.bytesPerSecond = 2 * kMiB;
        // A rate left on a record that stopped is not news.
        Record paused = withStatus(Status::Paused);
        paused.bytesPerSecond = 3 * kMiB;
        Record failed = withStatus(Status::Failed, Failure::Network);
        failed.bytesPerSecond = 5 * kMiB;
        QCOMPARE(aggregateRate({moving, paused, failed}), 2.0);
        QCOMPARE(aggregateRate({paused, failed}), 0.0);
    }

    void aRetryableFailureResumesAnExpiredOneNeedsANewSource() {
        const DownloadRow retryable = rowOf(withStatus(Status::Failed, Failure::ServerUnavailable));
        QVERIFY(retryable.canResume);
        QVERIFY(retryable.canRetry);
        QVERIFY(!retryable.requiresNewSource);
        const DownloadRow expired = rowOf(withStatus(Status::Failed, Failure::MissingFile));
        QVERIFY(!expired.canResume);
        QVERIFY(!expired.canRetry);
        QVERIFY(expired.requiresNewSource);
        QVERIFY(!expired.canPause);
    }

    void aFinishedDownloadShowsOneSizeAndFullProgress() {
        Record record = withStatus(Status::Done);
        record.downloadedBytes = 4 * kGiB;
        record.subtitleLang = u"en"_s;
        const DownloadRow row = rowOf(record);
        QCOMPARE(row.downloadedLine, u"4.0 GB"_s);
        QCOMPARE(row.progress, 1.0);
        QCOMPARE(row.subs, u"en"_s);
    }

    void anUnknownSizeSaysSo() {
        Record record = view();
        record.totalBytes = 0;
        const DownloadRow row = rowOf(record);
        QCOMPARE(row.downloadedLine, u"SIZE UNKNOWN \u00b7 1.0 GB"_s);
        QCOMPARE(row.progress, 0.0);
        Record done = withStatus(Status::Done);
        done.totalBytes = 0;
        QCOMPARE(rowOf(done).downloadedLine, u"SIZE UNKNOWN"_s);
    }

    void rowArtworkPrefersTheLandscapeStill() {
        QCOMPARE(rowOf(view()).rowArtwork, u"https://img.test/poster.jpg"_s);
        Record record = view();
        record.media.landscapeArtwork = u"https://img.test/still.jpg"_s;
        QCOMPARE(rowOf(record).rowArtwork, u"https://img.test/still.jpg"_s);
    }

    void theRateReadsPausedOrMoving() {
        QCOMPARE(rateFigure(0, false), (RateFigure{u"0.0"_s, u"MB/s"_s}));
        QCOMPARE(rateFigure(3, true), (RateFigure{u"PAUSED"_s, QString()}));
        QCOMPARE(rateFigure(12.345, false), (RateFigure{u"12.3"_s, u"MB/s"_s}));
    }

    void theChartIs28SlotsAgainstThePeakWithTheNewestFourLit() {
        const QList<ChartBar> bars = chartBars({1, 2, 4});
        QCOMPARE(bars.size(), 28);
        for (int i = 0; i < 25; ++i) {
            QCOMPARE(bars[i].fraction, kChartFloor);
        }
        QCOMPARE(bars[27].fraction, kChartCeiling);
        QCOMPARE(bars[26].fraction, 0.5 * kChartCeiling);
        QCOMPARE(bars[25].fraction, 0.25 * kChartCeiling);
        for (int i = 24; i < 28; ++i) {
            QCOMPARE(bars[i].opacity, 1.0);
        }
        QCOMPARE(bars[0].opacity, 0.35);
        QVERIFY(std::abs(bars[23].opacity - (0.35 + (23.0 / 28) * 0.45)) < 1e-9);
        for (const ChartBar& bar : chartBars({})) {
            QCOMPARE(bar.fraction, kChartFloor);
        }
        QList<double> history(30, 0.0);
        history.append(8);
        history.append(QList<double>(27, 2.0));
        const QList<ChartBar> longBars = chartBars(history);
        QCOMPARE(longBars[0].fraction, kChartCeiling);
        QCOMPARE(longBars[27].fraction, 0.25 * kChartCeiling);
        QCOMPARE(peakText({0.4, 3.25, 1}), u"PEAK 3.3 MB/S"_s);
        QCOMPARE(peakText({}), u"PEAK 0.0 MB/S"_s);
    }

    void throughputKeepsTheNewest28Samples() {
        QList<double> samples;
        for (int i = 0; i < 30; ++i) {
            samples = pushThroughputSample(samples, i);
        }
        QCOMPARE(samples.size(), 28);
        QCOMPARE(samples.first(), 2.0);
        QCOMPARE(pushThroughputSample({}, -5), (QList<double>{0.0}));
    }

    void theSummaryCountsEveryStateItHas() {
        Record done = withStatus(Status::Done);
        const QList<DownloadRow> rows{rowOf(view()), rowOf(withStatus(Status::Queued)), rowOf(done),
                                      rowOf(done), rowOf(done)};
        QCOMPARE(summaryLine(rows), u"1 downloading \u00b7 1 waiting \u00b7 3 ready"_s);
        QCOMPARE(summaryLine({rowOf(withStatus(Status::Failed, Failure::Network))}), u"1 failed"_s);
        QCOMPARE(summaryLine({}), QString());
        QCOMPARE(readyHeadline(3, static_cast<quint64>(53.4 * kGiB)), u"3 \u00b7 53.4 GB"_s);
    }

    void storageCountsFinishedFilesBySizeAndTransfersByWhatArrived() {
        Record done = withStatus(Status::Done);
        done.totalBytes = 600;
        done.downloadedBytes = 600;
        Record failed = withStatus(Status::Failed, Failure::Network);
        failed.totalBytes = 1000;
        failed.downloadedBytes = 200;
        const StorageFigures figures = storageFigures({done, failed}, 200);
        QCOMPARE(figures.storedBytes, 600ULL);
        QCOMPARE(figures.inFlightBytes, 200ULL);
        QCOMPARE(figures.usedFraction, 0.8);
        QCOMPARE(figures.storedFraction, 0.6);
        QCOMPARE(freeLine(std::nullopt), u"free space unknown"_s);
        QCOMPARE(freeLine(kGiB), u"1.0 GB free"_s);
        QCOMPARE(splitBytes(55.5 * static_cast<double>(kGiB)), (SplitBytes{u"55.5"_s, u"GB"_s}));
        QCOMPARE(splitBytes(0), (SplitBytes{u"0"_s, u"B"_s}));
        QCOMPARE(addedLabel(0), u"ADDED UNKNOWN"_s);
    }

    void filtersMatchTheWayTheTauriPageDoes() {
        QVERIFY(matchesFilter(Status::Failed, DownloadFilter::Active));
        QVERIFY(matchesFilter(Status::Queued, DownloadFilter::Active));
        QVERIFY(!matchesFilter(Status::Done, DownloadFilter::Active));
        QVERIFY(matchesFilter(Status::Done, DownloadFilter::Ready));
        QVERIFY(!matchesFilter(Status::Paused, DownloadFilter::Ready));
        QVERIFY(matchesFilter(Status::Failed, DownloadFilter::Failed));
        QVERIFY(!matchesFilter(Status::Paused, DownloadFilter::Failed));
        QVERIFY(matchesFilter(Status::Done, DownloadFilter::All));
    }

    void countsFollowTheFilters() {
        const QList<int> counts = filterCounts(
            {Status::Done, Status::Done, Status::Failed, Status::Downloading, Status::Paused});
        QCOMPARE(counts, (QList<int>{5, 3, 2, 1}));
        QCOMPARE(filterCounts({}), (QList<int>{0, 0, 0, 0}));
    }

    void everyFilterHasALineForWhenItShowsNothing() {
        for (const DownloadFilter filter : {DownloadFilter::All, DownloadFilter::Active,
                                            DownloadFilter::Ready, DownloadFilter::Failed}) {
            QVERIFY(!noMatchesLine(filter).isEmpty());
        }
    }

    void theTimeLeftRoundsUpAndNeedsASizeAndARate() {
        QCOMPARE(etaSeconds(1000, 0, 100), std::optional<qint64>(10));
        QCOMPARE(etaSeconds(1001, 0, 100), std::optional<qint64>(11));
        QVERIFY(!etaSeconds(0, 0, 100).has_value());
        QVERIFY(!etaSeconds(1000, 0, 0).has_value());
        QVERIFY(!etaSeconds(1000, 1000, 100).has_value());
        QVERIFY(!etaSeconds(1000, 2000, 100).has_value());
    }

    void theTimeLeftReadsInTheLargestUnitThatFits() {
        QCOMPARE(formatEta(45), u"45s left"_s);
        QCOMPARE(formatEta(60), u"1m left"_s);
        QCOMPARE(formatEta(61), u"2m left"_s);
        QCOMPARE(formatEta(59 * 60), u"59m left"_s);
        QCOMPARE(formatEta(65 * 60), u"1h 5m left"_s);
        QCOMPARE(formatEta(3600), u"1h 0m left"_s);
    }

    void pauseAllStopsWhatMovesAndRemembersIt() {
        const QList<PausableTransfer> transfers{{u"a"_s, Status::Downloading},
                                                {u"b"_s, Status::Queued},
                                                {u"c"_s, Status::Paused},
                                                {u"d"_s, Status::Done},
                                                {u"e"_s, Status::Failed}};
        const PauseAllPlan plan = planPauseAll(transfers, {});
        QCOMPARE(plan.pause, (QStringList{u"a"_s, u"b"_s}));
        QCOMPARE(plan.remembered, (QSet<QString>{u"a"_s, u"b"_s}));
        // "c" was paused by hand: not remembered, so Resume all leaves it alone.
        QVERIFY(!plan.remembered.contains(u"c"_s));
    }

    void anEarlierBulkPauseIsRememberedAndResumeAllRestartsOnlyThose() {
        const QSet<QString> earlier{u"c"_s};
        const QList<PausableTransfer> transfers{
            {u"a"_s, Status::Downloading}, {u"c"_s, Status::Paused}, {u"p"_s, Status::Paused}};
        const PauseAllPlan plan = planPauseAll(transfers, earlier);
        QCOMPARE(plan.remembered, (QSet<QString>{u"a"_s, u"c"_s}));
        QCOMPARE(planResumeAll(transfers, earlier), (QStringList{u"c"_s}));
    }

    void thePageReadsAsPausedAllOnlyWhenNothingMovesAndTheBulkPausedOnesStayStopped() {
        const QSet<QString> remembered{u"a"_s, u"b"_s};
        QVERIFY(!isPausedAll({{u"a"_s, Status::Paused}}, {}));
        QVERIFY(isPausedAll({{u"a"_s, Status::Paused}, {u"b"_s, Status::Paused}}, remembered));
        // One of them was started again: not paused all.
        QVERIFY(
            !isPausedAll({{u"a"_s, Status::Paused}, {u"b"_s, Status::Downloading}}, remembered));
        // Something else moves: not paused all.
        QVERIFY(!isPausedAll({{u"a"_s, Status::Paused}, {u"z"_s, Status::Queued}}, remembered));
        // Nothing the bulk pause stopped is left in the list.
        QVERIFY(!isPausedAll({{u"x"_s, Status::Done}}, remembered));
    }
};

QTEST_MAIN(DownloadsPresentationTest)
#include "tst_downloads_presentation.moc"
