#include "downloads/SegmentTable.h"

#include <QTest>

using namespace halo::core::downloads;
using namespace std::chrono_literals;
using Qt::Literals::StringLiterals::operator""_s;

namespace {
constexpr quint64 kMiB = 1024ULL * 1024;
using Clock = SegmentTable::Clock;

QByteArray bytes(char value, qsizetype count) {
    return QByteArray(count, value);
}
}  // namespace

class SegmentTableTest : public QObject {
    Q_OBJECT

private slots:
    void aSplitShortensTheBusySegmentAndStartsTheRestUnassigned() {
        SegmentTable table = SegmentTable::contiguous(0, 100 * kMiB);
        const quint32 first = table.segments().first().key;
        table.begin(first, 1);
        const auto step = table.choose(Clock::now());
        QVERIFY(step.has_value());
        const auto key = table.takeStep(*step);
        QVERIFY(key.has_value());
        QCOMPARE(table.segments().size(), 2);
        QCOMPARE(table.segments().at(0).end, 50 * kMiB);
        QCOMPARE(table.segments().at(1).start, 50 * kMiB);
        QCOMPARE(table.segments().at(1).end, 100 * kMiB);
        QVERIFY(!table.segments().at(1).connection.has_value());
        QCOMPARE(*key, table.segments().at(1).key);
    }

    void aSegmentWaitingToRetryCountsAsTakenUntilItsTime() {
        SegmentTable table = SegmentTable::contiguous(0, 8 * kMiB);
        const auto now = Clock::now();
        table.get(table.segments().first().key)->retryAt = now + 5s;
        // Taken, and too small to split in two halves worth a connection.
        QVERIFY(!table.choose(now, 9 * kMiB).has_value());
        QVERIFY(table.choose(now + 6s).has_value());
        QCOMPARE(*table.nextRetry(now), now + 5s);
        QVERIFY(!table.nextRetry(now + 6s).has_value());
    }

    void anUnknownSizeIsNeverSplit() {
        SegmentTable table = SegmentTable::contiguous(0, kUnboundedEnd);
        QVERIFY(!table.choose(Clock::now()).has_value());
    }

    void anUnstartedSegmentIsGivenBackToTheOneBeforeIt() {
        SegmentTable table = SegmentTable::contiguous(0, 100 * kMiB);
        const quint32 first = table.segments().first().key;
        table.begin(first, 1);
        const auto key = table.takeStep(*table.choose(Clock::now()));
        QVERIFY(key.has_value());
        QVERIFY(table.absorbNext(first));
        QCOMPARE(table.segments().size(), 1);
        QCOMPARE(table.segments().first().end, 100 * kMiB);
        // A segment a connection serves, or that has bytes, stays.
        const auto again = table.takeStep(*table.choose(Clock::now()));
        table.begin(*again, 2);
        QVERIFY(!table.absorbNext(first));
    }

    void progressIsTheSumOfEverySegmentsBytes() {
        SegmentTable table = SegmentTable::contiguous(0, 100 * kMiB);
        const quint32 first = table.segments().first().key;
        table.begin(first, 1);
        QVERIFY(table.record(first, bytes('a', 1000)));
        const auto second = table.takeStep(*table.choose(Clock::now()));
        table.begin(*second, 2);
        QVERIFY(table.record(*second, bytes('b', 500)));
        QCOMPARE(table.received(), quint64(1500));
        QVERIFY(!table.isComplete());
    }

    void theSidecarRoundTripsAndResumesEachSegment() {
        SegmentTable table = SegmentTable::contiguous(0, 100 * kMiB);
        const quint32 first = table.segments().first().key;
        table.begin(first, 1);
        QVERIFY(table.record(first, bytes('a', 4096)));
        const auto second = table.takeStep(*table.choose(Clock::now()));
        table.begin(*second, 2);
        QVERIFY(table.record(*second, bytes('b', 100)));
        const QByteArray raw = encodeTable(table.saved(100 * kMiB, u"\"v1\""_s));
        const auto decoded = decodeTable(raw);
        QVERIFY(decoded.has_value());
        const quint64 secondStart = table.segments().at(1).start;
        const auto restored =
            SegmentTable::restore(*decoded, 100 * kMiB, u"\"v1\""_s, secondStart + 100);
        QVERIFY(restored.has_value());
        QCOMPARE(restored->segments().size(), 2);
        QCOMPARE(restored->segments().at(0).position, quint64(4096));
        QCOMPARE(restored->segments().at(1).position, secondStart + 100);
        QVERIFY(!restored->segments().at(0).connection.has_value());
    }

    void finishedNeighboursFoldIntoOneSegmentOnRestore() {
        SavedTable saved;
        saved.total = 30;
        saved.validator = u"v"_s;
        saved.segments = {{0, 10, 10}, {10, 20, 10}, {20, 30, 3}};
        const auto restored = SegmentTable::restore(saved, 30, u"v"_s, 23);
        QVERIFY(restored.has_value());
        // Each finished segment absorbs the next, which carries on into the third.
        QCOMPARE(restored->segments().size(), 1);
        QCOMPARE(restored->segments().at(0).end, quint64(30));
        QCOMPARE(restored->segments().at(0).position, quint64(23));
    }

    void aSidecarThatNoLongerFitsTheDownloadIsRefused() {
        SavedTable good;
        good.total = 30;
        good.validator = u"v"_s;
        good.segments = {{0, 15, 5}, {15, 30, 0}};
        QVERIFY(SegmentTable::restore(good, 30, u"v"_s, 15).has_value());
        QVERIFY(!SegmentTable::restore(good, 31, u"v"_s, 15).has_value());     // another size
        QVERIFY(!SegmentTable::restore(good, 30, u"w"_s, 15).has_value());     // another file
        QVERIFY(!SegmentTable::restore(good, 30, QString(), 15).has_value());  // no validator
        QVERIFY(!SegmentTable::restore(good, 30, u"v"_s, 14).has_value());     // part too short
        SavedTable gap = good;
        gap.segments = {{0, 10, 0}, {12, 30, 0}};
        QVERIFY(!SegmentTable::restore(gap, 30, u"v"_s, 0).has_value());
        SavedTable overrun = good;
        overrun.segments = {{0, 15, 16}, {15, 30, 0}};
        QVERIFY(!SegmentTable::restore(overrun, 30, u"v"_s, 30).has_value());
        SavedTable shortOfEnd = good;
        shortOfEnd.segments = {{0, 15, 0}};
        QVERIFY(!SegmentTable::restore(shortOfEnd, 30, u"v"_s, 0).has_value());
        SavedTable backwards = good;
        backwards.segments = {{0, 15, 0}, {15, 10, 0}};
        QVERIFY(!SegmentTable::restore(backwards, 30, u"v"_s, 0).has_value());
    }

    void aPartFromBeforeSidecarsIsOneFinishedSegmentAndTheRest() {
        const SegmentTable table = SegmentTable::contiguous(400, 1000);
        QCOMPARE(table.segments().size(), 2);
        QVERIFY(table.segments().at(0).isComplete());
        QCOMPARE(table.segments().at(1).position, quint64(400));
        QCOMPARE(table.received(), quint64(400));
    }

    void sidecarBytesThatAreNotATableAreRefused() {
        QVERIFY(!decodeTable("not json").has_value());
        QVERIFY(!decodeTable("[]").has_value());
        QVERIFY(
            !decodeTable(R"({"version":1,"total":-1,"validator":"v","segments":[]})").has_value());
        QVERIFY(
            !decodeTable(R"({"version":1,"total":10,"validator":"v","segments":[{"start":"a"}]})")
                 .has_value());
        QVERIFY(
            decodeTable(R"({"version":1,"total":10,"validator":"v","segments":[]})").has_value());
    }

    void matchingOverlapBytesPassInEitherOrder() {
        SegmentTable table = SegmentTable::contiguous(0, 100 * kMiB);
        const quint32 first = table.segments().first().key;
        table.begin(first, 1);
        const quint32 second = *table.takeStep(*table.choose(Clock::now()));
        table.begin(second, 2);
        const QByteArray same = bytes('x', kOverlapBytes);
        // The next segment's own bytes first, then the overlap from the one before.
        QVERIFY(table.record(second, same));
        QVERIFY(table.handOverOverlap(first, same));
        // Overlap first, then the bytes.
        SegmentTable other = SegmentTable::contiguous(0, 100 * kMiB);
        const quint32 a = other.segments().first().key;
        other.begin(a, 1);
        const quint32 b = *other.takeStep(*other.choose(Clock::now()));
        other.begin(b, 2);
        QVERIFY(other.handOverOverlap(a, same));
        QVERIFY(other.record(b, same));
    }

    void differentOverlapBytesAreAMismatch() {
        SegmentTable table = SegmentTable::contiguous(0, 100 * kMiB);
        const quint32 first = table.segments().first().key;
        table.begin(first, 1);
        const quint32 second = *table.takeStep(*table.choose(Clock::now()));
        table.begin(second, 2);
        QVERIFY(table.record(second, bytes('x', kOverlapBytes)));
        QVERIFY(!table.handOverOverlap(first, bytes('y', kOverlapBytes)));
        // And the other way round: the overlap is known before the bytes arrive.
        SegmentTable other = SegmentTable::contiguous(0, 100 * kMiB);
        const quint32 a = other.segments().first().key;
        other.begin(a, 1);
        const quint32 b = *other.takeStep(*other.choose(Clock::now()));
        other.begin(b, 2);
        QVERIFY(other.handOverOverlap(a, bytes('y', kOverlapBytes)));
        QVERIFY(!other.record(b, bytes('x', 10)));
    }

    void theOverlapStopsAtTheEndOfTheFileAndSkipsResumedSegments() {
        SegmentTable table = SegmentTable::contiguous(0, 100);
        const quint32 first = table.segments().first().key;
        table.begin(first, 1);
        const auto step = SplitSegment{0, 90};
        const quint32 second = *table.takeStep(step);
        QCOMPARE(table.overlapWanted(first, 100), qsizetype(10));
        QCOMPARE(table.overlapWanted(second, 100), qsizetype(0));  // nothing after it
        // A next segment resumed with bytes but no recorded head cannot be compared.
        SavedTable saved;
        saved.total = 200;
        saved.validator = u"v"_s;
        saved.segments = {{0, 100, 100}, {100, 200, 30}};
        const auto restored = SegmentTable::restore(saved, 200, u"v"_s, 130);
        QVERIFY(restored.has_value());
        QCOMPARE(restored->overlapWanted(restored->segments().first().key, 200), qsizetype(0));
    }

    void sidecarPathsSitBesideThePart() {
        QCOMPARE(tablePath(u"C:/v/a.mkv.part"_s), u"C:/v/a.mkv.part.segments"_s);
        QCOMPARE(tableTempPath(tablePath(u"a.part"_s)), u"a.part.segments.tmp"_s);
    }
};

QTEST_MAIN(SegmentTableTest)
#include "tst_segment_table.moc"
