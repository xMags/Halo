#include "downloads/DownloadsPresentation.h"

#include <QTest>

using namespace halo::core::downloads;
using Qt::Literals::StringLiterals::operator""_s;

class DownloadsPresentationTest : public QObject {
    Q_OBJECT

private slots:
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
