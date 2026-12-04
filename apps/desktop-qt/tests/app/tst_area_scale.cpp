#include "art/AreaScale.h"
#include "art/ArtworkImageProvider.h"

#include <QBuffer>

#include <QImage>
#include <QRect>
#include <QTest>

namespace {

QImage strip(std::initializer_list<int> greys) {
    QImage image(static_cast<int>(greys.size()), 1, QImage::Format_ARGB32_Premultiplied);
    int x = 0;
    for (const int grey : greys) {
        image.setPixel(x++, 0, qRgba(grey, grey, grey, 255));
    }
    return image;
}

int greyAt(const QImage& image, int x, int y = 0) {
    return qRed(image.pixel(x, y));
}

class AreaScaleTest : public QObject {
    Q_OBJECT

private slots:
    void halvingAveragesPairs() {
        const QImage out = halo::app::areaScale(strip({0, 0, 255, 255, 100, 200}), QSize(3, 1));
        QCOMPARE(out.size(), QSize(3, 1));
        QCOMPARE(greyAt(out, 0), 0);
        QCOMPARE(greyAt(out, 1), 255);
        QCOMPARE(greyAt(out, 2), 150);
    }

    void partialPixelsAreWeightedByCoverage() {
        // Three into two: each output covers one and a half source pixels.
        const QImage out = halo::app::areaScale(strip({0, 90, 180}), QSize(2, 1));
        QCOMPARE(greyAt(out, 0), 30);   // (0 + 0.5 * 90) / 1.5
        QCOMPARE(greyAt(out, 1), 150);  // (0.5 * 90 + 180) / 1.5
    }

    void bothAxesAndTransparencyKeepNoFringe() {
        QImage square(4, 4, QImage::Format_ARGB32_Premultiplied);
        square.fill(Qt::transparent);
        // The top-left quarter is opaque white.
        for (int y = 0; y < 2; ++y) {
            for (int x = 0; x < 2; ++x) {
                square.setPixel(x, y, qRgba(255, 255, 255, 255));
            }
        }
        const QImage out = halo::app::areaScale(square, QSize(2, 2));
        QCOMPARE(qAlpha(out.pixel(0, 0)), 255);
        QCOMPARE(greyAt(out, 0, 0), 255);
        QCOMPARE(qAlpha(out.pixel(1, 1)), 0);
        QCOMPARE(greyAt(out, 1, 1), 0);
    }

    void theSameSizeOrAGrowingSizeIsNotAveraged() {
        const QImage same = halo::app::areaScale(strip({10, 20}), QSize(2, 1));
        QCOMPARE(greyAt(same, 0), 10);
        QCOMPARE(greyAt(same, 1), 20);
        QCOMPARE(halo::app::areaScale(strip({10, 20}), QSize(4, 1)).size(), QSize(4, 1));
    }

    void nothingFromNothing() {
        QVERIFY(halo::app::areaScale(QImage(), QSize(2, 2)).isNull());
        QVERIFY(halo::app::areaScale(strip({1}), QSize()).isNull());
    }

    void artworkComesBackCutAndSizedToTheFrame() {
        QImage poster(300, 444, QImage::Format_ARGB32);
        poster.fill(qRgb(200, 40, 40));
        QByteArray bytes;
        QBuffer buffer(&bytes);
        QVERIFY(buffer.open(QIODevice::WriteOnly));
        QVERIFY(poster.save(&buffer, "PNG"));
        QString error;
        const QImage framed = halo::app::decodeArtwork(bytes, QSize(215, 323), 0.5, &error);
        QCOMPARE(framed.size(), QSize(215, 323));
        QCOMPARE(qRed(framed.pixel(100, 100)), 200);
        // One side given: the picture's own aspect for the other.
        QCOMPARE(halo::app::decodeArtwork(bytes, QSize(150, 0), 0.5, &error).size(), QSize(150, 222));
        // Nothing asked: the picture as it is.
        QCOMPARE(halo::app::decodeArtwork(bytes, QSize(0, 0), 0.5, &error).size(), QSize(300, 444));
    }

    void bytesThatAreNoPictureSaySo() {
        QString error;
        QVERIFY(halo::app::decodeArtwork(QByteArray("not a picture"), QSize(10, 10), 0.5, &error).isNull());
        QVERIFY(!error.isEmpty());
    }

    void coverCropCutsTheLongerSideAroundTheCentre() {
        // A 300x450 poster into a 2:3 frame: all of it.
        QCOMPARE(halo::app::coverCrop(QSize(300, 450), QSize(210, 315)), QRect(0, 0, 300, 450));
        // A 300x444 poster is a touch wide for 2:3: the sides lose two pixels each.
        QCOMPARE(halo::app::coverCrop(QSize(300, 444), QSize(210, 315)), QRect(2, 0, 296, 444));
        // A 16:9 still into a square: the middle.
        QCOMPARE(halo::app::coverCrop(QSize(1600, 900), QSize(100, 100)), QRect(350, 0, 900, 900));
        // A tall picture into a wide frame: the top and bottom go.
        QCOMPARE(halo::app::coverCrop(QSize(100, 400), QSize(200, 100)), QRect(0, 175, 100, 50));
        QVERIFY(halo::app::coverCrop(QSize(), QSize(1, 1)).isEmpty());
        // A taller picture can be cut nearer its top; the sides stay centred.
        QCOMPARE(halo::app::coverCrop(QSize(100, 400), QSize(200, 100), 0.2), QRect(0, 70, 100, 50));
        QCOMPARE(halo::app::coverCrop(QSize(100, 400), QSize(200, 100), 0), QRect(0, 0, 100, 50));
        QCOMPARE(halo::app::coverCrop(QSize(100, 400), QSize(200, 100), 7), QRect(0, 350, 100, 50));
        QCOMPARE(halo::app::coverCrop(QSize(1600, 900), QSize(100, 100), 0), QRect(350, 0, 900, 900));
    }
};

}  // namespace

QTEST_APPLESS_MAIN(AreaScaleTest)
#include "tst_area_scale.moc"
