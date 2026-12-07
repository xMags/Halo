#include "layout/PixelSnap.h"

#include <QTest>

#include <cmath>

using halo::app::PixelSnap;
using halo::app::snapBox;
using halo::app::wholeDevicePixels;

namespace {

/// Whether `value` logical pixels is a whole number of device pixels.
bool onPixel(double value, double ratio) {
    const double device = value * ratio;
    return std::abs(device - std::round(device)) < 1e-9;
}

}  // namespace

class PixelSnapTest : public QObject {
    Q_OBJECT

private slots:
    void edgesLandOnDevicePixels_data() {
        QTest::addColumn<double>("x");
        QTest::addColumn<double>("y");
        QTest::addColumn<double>("width");
        QTest::addColumn<double>("height");
        QTest::addColumn<double>("ratio");
        QTest::newRow("125%, a search box") << 1046.0 << 46.3 << 300.0 << 32.0 << 1.25;
        QTest::newRow("125%, scrolled") << 20.0 << 337.613 << 168.0 << 299.0 << 1.25;
        QTest::newRow("150%") << 10.1 << 7.7 << 45.5 << 19.0 << 1.5;
        QTest::newRow("175%") << 0.3 << 0.3 << 46.0 << 38.0 << 1.75;
    }

    void edgesLandOnDevicePixels() {
        QFETCH(double, x);
        QFETCH(double, y);
        QFETCH(double, width);
        QFETCH(double, height);
        QFETCH(double, ratio);
        const PixelSnap snap = snapBox({x, y}, {width, height}, ratio, false);
        const double left = x + snap.offset.x();
        const double top = y + snap.offset.y();
        QVERIFY(onPixel(left, ratio));
        QVERIFY(onPixel(top, ratio));
        QVERIFY(onPixel(left + width * snap.scale.width(), ratio));
        QVERIFY(onPixel(top + height * snap.scale.height(), ratio));
        // Never more than half a device pixel from where layout put it.
        QVERIFY(std::abs(snap.offset.x()) <= 0.5 / ratio + 1e-9);
        QVERIFY(std::abs(snap.offset.y()) <= 0.5 / ratio + 1e-9);
    }

    void neighboursKeepTheirSharedEdge() {
        // Two boxes side by side, the second starting where the first ends.
        const double ratio = 1.25;
        const PixelSnap first = snapBox({10.3, 0}, {100.4, 10}, ratio, false);
        const PixelSnap second = snapBox({110.7, 0}, {50, 10}, ratio, false);
        const double firstRight = 10.3 + first.offset.x() + 100.4 * first.scale.width();
        const double secondLeft = 110.7 + second.offset.x();
        QCOMPARE(firstRight, secondLeft);
    }

    void textMovesWithoutStretching() {
        const PixelSnap snap = snapBox({12.3, 40.9}, {200, 20}, 1.25, true);
        QCOMPARE(snap.scale, QSizeF(1, 1));
        QVERIFY(onPixel(40.9 + snap.offset.y(), 1.25));
    }

    void unusableRatiosLeaveTheBoxAlone() {
        QCOMPARE(snapBox({1.3, 2.7}, {10, 10}, 0.0, false), PixelSnap{});
        QCOMPARE(snapBox({1.3, 2.7}, {10, 10}, std::nan(""), false), PixelSnap{});
    }

    void wholePixelWidths() {
        QCOMPARE(wholeDevicePixels(1.0, 1.25), 0.8);  // one device pixel
        QCOMPARE(wholeDevicePixels(2.0, 1.25), 2.4);  // three
        QCOMPARE(wholeDevicePixels(0.2, 1.25), 0.8);  // never less than one
        QCOMPARE(wholeDevicePixels(0.0, 1.25), 0.0);  // no border stays none
        QCOMPARE(wholeDevicePixels(1.0, 1.0), 1.0);
        QCOMPARE(wholeDevicePixels(1.0, 1.5), 4.0 / 3.0);  // 1.5 rounds to two
    }

    // A box scrolled by whole device pixels keeps its snap: the new one
    // differs only by floating-point rounding and must not count as a change,
    // or every aligned item redraws on every frame of a scroll.
    void aWholePixelMoveKeepsTheSnap() {
        const double ratio = 1.25;
        const QPointF origin(150.3, 401.7);
        const PixelSnap before = snapBox(origin, {210, 315}, ratio, false);
        for (int steps = 1; steps < 400; ++steps) {
            const double moved = std::round(steps * 7.3 * ratio) / ratio;
            const PixelSnap after = snapBox(origin - QPointF(0, moved), {210, 315}, ratio, false);
            QVERIFY2(sameOnScreen(before, after), qPrintable(QString::number(steps)));
        }
        // A real change still counts.
        QVERIFY(!sameOnScreen(before, snapBox(origin + QPointF(0, 0.3), {210, 315}, ratio, false)));
    }
};

QTEST_APPLESS_MAIN(PixelSnapTest)
#include "tst_pixel_snap.moc"
