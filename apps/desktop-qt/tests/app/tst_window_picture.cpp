#include "diagnostics/WindowPicture.h"

#include <QImage>
#include <QTest>

#include <cmath>
#include <cstdint>
#include <cstring>

namespace {

/// The PQ code (0..1023) for light in nits.
std::uint32_t pqCode(double nits) {
    const double m1 = 0.1593017578125, m2 = 78.84375, c1 = 0.8359375, c2 = 18.8515625,
                 c3 = 18.6875;
    const double y = std::pow(nits / 10000.0, m1);
    return static_cast<std::uint32_t>(std::lround(std::pow((c1 + c2 * y) / (1 + c3 * y), m2) * 1023));
}

/// One pixel packed as the swapchain stores it, in an image that claims to
/// be 8-bit RGBA (as Qt's grab of an HDR10 window does).
QImage packed(std::uint32_t r, std::uint32_t g, std::uint32_t b) {
    QImage image(1, 1, QImage::Format_RGBA8888_Premultiplied);
    const std::uint32_t word = r | (g << 10) | (b << 20) | (3U << 30);
    std::memcpy(image.scanLine(0), &word, sizeof(word));
    return image;
}

}  // namespace

class WindowPictureTest : public QObject {
    Q_OBJECT

private slots:
    void sdrWhiteBecomesWhite() {
        const std::uint32_t white = pqCode(120);
        const QRgb pixel = halo::diagnostics::sdrPictureFromHdr10(packed(white, white, white), 120).pixel(0, 0);
        QVERIFY(qRed(pixel) >= 253 && qGreen(pixel) >= 253 && qBlue(pixel) >= 253);
    }

    void brighterThanSdrWhiteClips() {
        const std::uint32_t bright = pqCode(1000);
        const QRgb pixel = halo::diagnostics::sdrPictureFromHdr10(packed(bright, bright, bright), 120).pixel(0, 0);
        QCOMPARE(qRed(pixel), 255);
        QCOMPARE(qGreen(pixel), 255);
        QCOMPARE(qBlue(pixel), 255);
    }

    void greyBelowWhiteKeepsItsLevel() {
        // 30 nits against a 120-nit white is a quarter of the light: sRGB 137.
        const std::uint32_t grey = pqCode(30);
        const QRgb pixel = halo::diagnostics::sdrPictureFromHdr10(packed(grey, grey, grey), 120).pixel(0, 0);
        QVERIFY2(std::abs(qRed(pixel) - 137) <= 2, qPrintable(QString::number(qRed(pixel))));
        QCOMPARE(qRed(pixel), qGreen(pixel));
        QCOMPARE(qGreen(pixel), qBlue(pixel));
    }

    void channelsComeFromTheirOwnBits() {
        // Pure BT.2020 red at SDR white: red stays strongest, blue lowest.
        const QRgb pixel = halo::diagnostics::sdrPictureFromHdr10(packed(pqCode(120), 0, 0), 120).pixel(0, 0);
        QCOMPARE(qRed(pixel), 255);
        QVERIFY(qGreen(pixel) == 0);
        QVERIFY(qBlue(pixel) == 0);
    }

    void blackStaysBlack() {
        const QRgb pixel = halo::diagnostics::sdrPictureFromHdr10(packed(0, 0, 0), 120).pixel(0, 0);
        QCOMPARE(pixel & 0xFFFFFFu, 0u);
    }
};

QTEST_APPLESS_MAIN(WindowPictureTest)
#include "tst_window_picture.moc"
