#include "mpv/DecoderWatch.h"

#include <QTest>

using halo::mpv::DecoderSample;
using halo::mpv::DecoderWatch;

namespace {

/// A hardware-decoded file playing well, with plenty buffered.
DecoderSample healthy(double seconds) {
    DecoderSample sample;
    sample.seconds = seconds;
    sample.hardware = true;
    sample.firstFrame = true;
    sample.playing = true;
    sample.positionSeconds = 100.0 + seconds;
    sample.bufferedSeconds = 20.0;
    sample.avsyncSeconds = 0.01;
    return sample;
}

/// Feeds samples every half second from `from` to `to`; the time of the
/// first that asked for a fall back, or -1.
template <typename Make>
double firstFallBack(DecoderWatch& watch, double from, double to, Make make) {
    for (double t = from; t <= to; t += 0.5) {
        if (watch.shouldFallBack(make(t))) {
            return t;
        }
    }
    return -1.0;
}

}  // namespace

class DecoderWatchTest : public QObject {
    Q_OBJECT

private slots:
    void healthyPlaybackNeverFallsBack() {
        DecoderWatch watch;
        QCOMPARE(firstFallBack(watch, 0.0, 600.0, healthy), -1.0);
    }

    void noFirstFrameWithDataBufferedFallsBack() {
        DecoderWatch watch;
        const double at = firstFallBack(watch, 0.0, 30.0, [](double t) {
            DecoderSample sample = healthy(t);
            sample.firstFrame = false;
            sample.playing = false;
            sample.positionSeconds = 0.0;
            return sample;
        });
        QCOMPARE(at, DecoderWatch::kStartTimeoutSeconds);
    }

    void aSlowNetworkIsNotADecoderFailure() {
        DecoderWatch watch;
        // Nothing buffered: no first frame and no movement for a minute.
        QCOMPARE(firstFallBack(watch, 0.0, 60.0,
                               [](double t) {
                                   DecoderSample sample = healthy(t);
                                   sample.firstFrame = false;
                                   sample.bufferedSeconds = 0.5;
                                   return sample;
                               }),
                 -1.0);
        QCOMPARE(firstFallBack(watch, 60.0, 120.0,
                               [](double t) {
                                   DecoderSample sample = healthy(t);
                                   sample.positionSeconds = 160.0;
                                   sample.bufferedSeconds = 1.0;
                                   return sample;
                               }),
                 -1.0);
    }

    void aFrozenPictureFallsBack() {
        DecoderWatch watch;
        QCOMPARE(firstFallBack(watch, 0.0, 10.0, healthy), -1.0);
        const double at = firstFallBack(watch, 10.5, 30.0, [](double t) {
            DecoderSample sample = healthy(t);
            sample.positionSeconds = 110.0;
            return sample;
        });
        // The healthy sample at 10 s already stood at 110: frozen from there.
        QCOMPARE(at, 10.0 + DecoderWatch::kFrozenTimeoutSeconds);
    }

    void pausedOrSeekingIsNotFrozen() {
        DecoderWatch watch;
        QCOMPARE(firstFallBack(watch, 0.0, 60.0,
                               [](double t) {
                                   DecoderSample sample = healthy(t);
                                   sample.playing = false;
                                   sample.positionSeconds = 100.0;
                                   return sample;
                               }),
                 -1.0);
        // Resumed: the run counts from here, not from when it paused.
        QCOMPARE(firstFallBack(watch, 60.0, 63.5,
                               [](double t) {
                                   DecoderSample sample = healthy(t);
                                   sample.positionSeconds = 100.0;
                                   return sample;
                               }),
                 -1.0);
    }

    void videoFallingBehindAudioFallsBack() {
        DecoderWatch watch;
        const double at = firstFallBack(watch, 0.0, 30.0, [](double t) {
            DecoderSample sample = healthy(t);
            sample.avsyncSeconds = t >= 5.0 ? 2.0 : 0.0;
            return sample;
        });
        QCOMPARE(at, 5.0 + DecoderWatch::kLagTimeoutSeconds);
    }

    void aBriefLagRecovers() {
        DecoderWatch watch;
        // Behind for 3 s, in sync for 1 s, behind for 3 s again: never 4 s in a row.
        QCOMPARE(firstFallBack(watch, 0.0, 60.0,
                               [](double t) {
                                   DecoderSample sample = healthy(t);
                                   const double phase = t - 4.0 * static_cast<int>(t / 4.0);
                                   sample.avsyncSeconds = phase < 3.0 ? -2.5 : 0.0;
                                   return sample;
                               }),
                 -1.0);
    }

    void softwareDecodingIsNotWatched() {
        DecoderWatch watch;
        QCOMPARE(firstFallBack(watch, 0.0, 60.0,
                               [](double t) {
                                   DecoderSample sample = healthy(t);
                                   sample.hardware = false;
                                   sample.positionSeconds = 100.0;
                                   return sample;
                               }),
                 -1.0);
    }

    void decidesOnceUntilReset() {
        DecoderWatch watch;
        const auto frozen = [](double t) {
            DecoderSample sample = healthy(t);
            sample.positionSeconds = 100.0;
            return sample;
        };
        QVERIFY(firstFallBack(watch, 0.0, 30.0, frozen) > 0.0);
        QCOMPARE(firstFallBack(watch, 30.0, 60.0, frozen), -1.0);
        watch.reset();
        QVERIFY(firstFallBack(watch, 60.0, 90.0, frozen) > 0.0);
    }
};

QTEST_GUILESS_MAIN(DecoderWatchTest)
#include "tst_decoder_watch.moc"
