#include "downloads/SegmentPlan.h"

#include <QTest>

using namespace halo::core::downloads;
using namespace std::chrono_literals;

namespace {
constexpr quint64 kMiB = 1024ULL * 1024;

PlanSegment segment(quint64 start, quint64 end, quint64 position, bool assigned) {
    return {start, end, position, assigned};
}
}  // namespace

class SegmentPlanTest : public QObject {
    Q_OBJECT

private slots:
    void anIdleSegmentIsResumedLargestRemainingFirst() {
        const QList<PlanSegment> segments{segment(0, 10 * kMiB, 9 * kMiB, false),
                                          segment(10 * kMiB, 30 * kMiB, 10 * kMiB, false),
                                          segment(30 * kMiB, 40 * kMiB, 30 * kMiB, true)};
        const auto step = chooseWork(segments);
        QVERIFY(step.has_value());
        QCOMPARE(std::get<ResumeSegment>(*step).index, 1);
    }

    void tiesGoToTheEarlierSegment() {
        const QList<PlanSegment> segments{segment(0, 8 * kMiB, 0, false),
                                          segment(8 * kMiB, 16 * kMiB, 8 * kMiB, false)};
        QCOMPARE(std::get<ResumeSegment>(*chooseWork(segments)).index, 0);
    }

    void finishedSegmentsAreNeverChosen() {
        const QList<PlanSegment> segments{segment(0, 8 * kMiB, 8 * kMiB, false)};
        QVERIFY(!chooseWork(segments).has_value());
    }

    void whenAllAreBusyTheBusiestIsSplitAtTheMiddleOfWhatRemains() {
        const QList<PlanSegment> segments{segment(0, 100 * kMiB, 20 * kMiB, true),
                                          segment(100 * kMiB, 150 * kMiB, 100 * kMiB, true)};
        const auto step = chooseWork(segments);
        QVERIFY(step.has_value());
        const auto split = std::get<SplitSegment>(*step);
        QCOMPARE(split.index, 0);
        QCOMPARE(split.at, 20 * kMiB + 40 * kMiB);
    }

    void aSegmentTooSmallToSplitGivesNothing() {
        const QList<PlanSegment> segments{segment(0, 6 * kMiB, 3 * kMiB, true)};
        QVERIFY(!chooseWork(segments).has_value());
        // The limit is inclusive: exactly the minimum can be split.
        const QList<PlanSegment> exact{segment(0, 4 * kMiB, 0, true)};
        QVERIFY(chooseWork(exact).has_value());
    }

    void anUnboundedSegmentCanBeSplitButNeverOverflows() {
        const QList<PlanSegment> segments{segment(0, kUnboundedEnd, 0, true)};
        const auto step = chooseWork(segments);
        QVERIFY(step.has_value());
        QVERIFY(std::get<SplitSegment>(*step).at > 0);
    }

    void retryDelayFollowsRetryAfterCappedOrBacksOff() {
        QCOMPARE(retryDelay(1, std::nullopt), 1s);
        QCOMPARE(retryDelay(2, std::nullopt), 2s);
        QCOMPARE(retryDelay(3, std::nullopt), 4s);
        QCOMPARE(retryDelay(9, std::nullopt), 4s);
        QCOMPARE(retryDelay(0, std::nullopt), 1s);
        QCOMPARE(retryDelay(1, 7), 7s);
        QCOMPARE(retryDelay(1, 3600), 60s);
    }

    void theBudgetStartsAtOneAndRampsOnceAnInterval() {
        const auto start = ConnectionBudget::Clock::now();
        ConnectionBudget budget(3, 250ms, start);
        QCOMPARE(budget.allowed(), 1);
        budget.ramp(start + 100ms);
        QCOMPARE(budget.allowed(), 1);
        budget.ramp(start + 250ms);
        QCOMPARE(budget.allowed(), 2);
        budget.ramp(start + 300ms);
        QCOMPARE(budget.allowed(), 2);
        budget.ramp(start + 500ms);
        QCOMPARE(budget.allowed(), 3);
        QVERIFY(!budget.nextRamp().has_value());
    }

    void aRefusalFixesTheCeilingAtWhatWasReceiving() {
        const auto start = ConnectionBudget::Clock::now();
        ConnectionBudget budget(8, 100ms, start);
        for (int step = 1; step <= 4; ++step) {
            budget.ramp(start + step * 100ms);
        }
        QCOMPARE(budget.allowed(), 5);
        budget.refuse(3);
        QCOMPARE(budget.allowed(), 3);
        budget.ramp(start + 900ms);
        QCOMPARE(budget.allowed(), 3);
        QVERIFY(!budget.nextRamp().has_value());
        // A refusal with nobody receiving still leaves one connection.
        ConnectionBudget lone(8, 100ms, start);
        lone.refuse(0);
        QCOMPARE(lone.allowed(), 1);
    }
};

QTEST_MAIN(SegmentPlanTest)
#include "tst_segment_plan.moc"
