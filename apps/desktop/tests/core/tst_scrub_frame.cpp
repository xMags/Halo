#include "mpv/ScrubFrame.h"

#include <QTest>

#include <array>
#include <vector>

using namespace halo::mpv;

class ScrubFrameTest : public QObject {
    Q_OBJECT

private slots:
    void bgrBecomesOpaqueRgbaAndStrideIsSkipped() {
        // One 2x1 BGR0 row with two bytes of padding after it.
        const std::array<unsigned char, 10> source{10, 20, 30, 0, 40, 50, 60, 0, 99, 99};
        const ScrubFrame frame = convertBgrFrame(source, 2, 1, 10);
        QVERIFY(frame.valid());
        QCOMPARE(frame.width, 2);
        QCOMPARE(frame.height, 1);
        const QByteArray expected("\x1E\x14\x0A\xFF\x3C\x32\x28\xFF", 8);
        QCOMPARE(frame.rgba, expected);
    }

    void wideFramesAreAveragedDownToThePreviewWidth() {
        const std::vector<unsigned char> source(640U * 2U * 4U, 100);
        const ScrubFrame frame = convertBgrFrame(source, 640, 2, 640 * 4);
        QCOMPARE(frame.width, 320);
        QCOMPARE(frame.height, 1);
        for (qsizetype index = 0; index < frame.rgba.size(); index += 4) {
            QCOMPARE(static_cast<unsigned char>(frame.rgba[index]), 100);
            QCOMPARE(static_cast<unsigned char>(frame.rgba[index + 3]), 255);
        }
    }

    void inconsistentInputGivesNoFrame() {
        const std::vector<unsigned char> small(7, 0);
        QVERIFY(!convertBgrFrame(small, 2, 1, 8).valid());         // too few bytes
        QVERIFY(!convertBgrFrame(small, 2, 1, 4).valid());         // stride under a row
        QVERIFY(!convertBgrFrame(small, 0, 1, 8).valid());         // no width
        QVERIFY(!convertBgrFrame(small, 9000, 1, 36000).valid());  // beyond the limit
    }
};

QTEST_MAIN(ScrubFrameTest)
#include "tst_scrub_frame.moc"
