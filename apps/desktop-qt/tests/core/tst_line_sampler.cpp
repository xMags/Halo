#include "rules/LineSampler.h"

#include <QTest>

#include <cmath>
#include <initializer_list>
#include <limits>
#include <optional>

using halo::core::LineSampler;

namespace {

/// Megabits per second as mpv's bytes per second.
double bytes(double mbps) {
    return mbps * 1'000'000.0 / 8.0;
}

void filling(LineSampler& sampler, std::initializer_list<double> mbps) {
    sampler.cacheIdleChanged(false);
    for (const double value : mbps) {
        sampler.cacheSpeed(bytes(value));
        sampler.tick();
    }
}

bool near(double a, double b) {
    return std::abs(a - b) < 1e-9;
}

}  // namespace

/// The same cases as the mobile player's `PlaybackLineSamplerTest`, so both
/// players measure a line alike.
class TestLineSampler : public QObject {
    Q_OBJECT

private slots:
    void aReadingNeedsFiveConsecutiveFillingSeconds() {
        LineSampler sampler;
        filling(sampler, {10, 10, 10, 10});
        QCOMPARE(sampler.session().peakMbps, 0.0);
        filling(sampler, {10});
        QVERIFY(near(sampler.session().peakMbps, 10.0));
    }

    void thePeakIsTheBestMovingAverageNotTheBestSecond() {
        LineSampler sampler;
        filling(sampler, {10, 10, 10, 10, 60, 10, 10});
        // 10,10,10,10,60 averages 20; no later window beats it.
        QVERIFY(near(sampler.session().peakMbps, 20.0));
    }

    void anIdleCacheBreaksTheRun() {
        LineSampler sampler;
        filling(sampler, {30, 30, 30, 30});
        sampler.cacheIdleChanged(true);
        sampler.tick();
        filling(sampler, {30, 30, 30, 30});
        QCOMPARE(sampler.session().peakMbps, 0.0);
    }

    void nothingIsSampledBeforeTheCacheSaysItIsFilling() {
        LineSampler sampler;
        for (int second = 0; second < 10; ++second) {
            sampler.cacheSpeed(bytes(50));
            sampler.tick();
        }
        QCOMPARE(sampler.session().peakMbps, 0.0);
    }

    void unusableSpeedsCountAsZero() {
        LineSampler sampler;
        sampler.cacheIdleChanged(false);
        for (const std::optional<double> speed :
             {std::optional<double>(), std::optional<double>(std::numeric_limits<double>::quiet_NaN()),
              std::optional<double>(-5.0),
              std::optional<double>(std::numeric_limits<double>::infinity()),
              std::optional<double>(bytes(25))}) {
            sampler.cacheSpeed(speed);
            sampler.tick();
        }
        QVERIFY(near(sampler.session().peakMbps, 5.0));
    }

    void aStallCountsOnlyAfterPlaybackStartedAndNotJustAfterASeek() {
        LineSampler beforeStart;
        beforeStart.pausedForCache(true, 1'000);
        QVERIFY(!beforeStart.session().stalled);

        LineSampler afterSeek;
        afterSeek.playbackStarted();
        afterSeek.seeked(10'000);
        afterSeek.pausedForCache(true, 12'999);
        QVERIFY(!afterSeek.session().stalled);
        afterSeek.pausedForCache(false, 13'500);
        afterSeek.pausedForCache(true, 13'000);
        QVERIFY(afterSeek.session().stalled);

        LineSampler plain;
        plain.playbackStarted();
        plain.pausedForCache(false, 5'000);
        QVERIFY(!plain.session().stalled);
        plain.pausedForCache(true, 5'000);
        QVERIFY(plain.session().stalled);
    }
};

QTEST_GUILESS_MAIN(TestLineSampler)
#include "tst_line_sampler.moc"
