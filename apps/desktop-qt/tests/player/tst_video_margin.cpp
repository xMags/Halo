#include "layout/VideoMargin.h"

#include <QTest>

class VideoMarginTest : public QObject {
    Q_OBJECT

private slots:
    void reservesTheTitleBarInPhysicalPixels() {
        // 32 logical pixels at 125 % are 40 of the 800 physical ones.
        QCOMPARE(halo::player::topMarginRatio(true, 800, 1.25), 0.05);
        QCOMPARE(halo::player::topMarginRatio(true, 640, 1.0), 0.05);
    }

    void reservesNothingWithoutATitleBar() {
        QCOMPARE(halo::player::topMarginRatio(false, 800, 1.25), 0.0);
    }

    void survivesAWindowWithNoHeight() {
        QCOMPARE(halo::player::topMarginRatio(true, 0, 1.0), 0.0);
    }
};

QTEST_APPLESS_MAIN(VideoMarginTest)
#include "tst_video_margin.moc"
