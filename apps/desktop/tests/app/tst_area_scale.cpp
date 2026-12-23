#include "art/AreaScale.h"
#include "art/ArtworkImageProvider.h"
#include "art/DeadLinks.h"
#include "art/LocalPictures.h"

#include <QBuffer>
#include <QFile>
#include <QQuickImageResponse>
#include <QQuickTextureFactory>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUrl>

#include <QImage>
#include <QImageReader>
#include <QImageWriter>
#include <QRect>
#include <QTest>
#include <QTransform>

#include <memory>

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

/// Saves a 100x50 logo, its left half in `colour` and the rest clear, and
/// returns its address as `image://art` takes it.
QString saveLogo(const QTemporaryDir& dir, const QString& name, QRgb colour) {
    QImage logo(100, 50, QImage::Format_ARGB32);
    logo.fill(Qt::transparent);
    for (int y = 0; y < logo.height(); ++y) {
        for (int x = 0; x < logo.width() / 2; ++x) {
            logo.setPixel(x, y, colour);
        }
    }
    const QString path = dir.filePath(name);
    return logo.save(path)
               ? QString::fromLatin1(QUrl::toPercentEncoding(QUrl::fromLocalFile(path).toString()))
               : QString();
}

/// The picture `provider` answers `id` with; null when it answers none.
QImage load(halo::app::ArtworkImageProvider& provider, const QString& id) {
    const std::unique_ptr<QQuickImageResponse> response(provider.requestImageResponse(id, {}));
    QSignalSpy finished(response.get(), &QQuickImageResponse::finished);
    if (!finished.wait(3000) || !response->errorString().isEmpty()) {
        return {};
    }
    const std::unique_ptr<QQuickTextureFactory> texture(response->textureFactory());
    return texture->image();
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

    // A photo stored on its side with an EXIF note to turn it upright is cut
    // as it is shown, not as it is stored, so it is not stretched.
    void aTurnedPhotoIsCutUpright() {
        // Upright: red, green and blue bands from the top.
        QImage upright(300, 444, QImage::Format_RGB32);
        upright.fill(qRgb(0, 200, 0));
        for (int y = 0; y < 148; ++y) {
            for (int x = 0; x < 300; ++x) {
                upright.setPixel(x, y, qRgb(220, 0, 0));
                upright.setPixel(x, 443 - y, qRgb(0, 0, 220));
            }
        }
        // Stored turned a quarter to the left, with a note to turn it back:
        // an EXIF block of one entry, orientation 6 (turn 90 degrees
        // clockwise), right after the JPEG's start marker.
        const QImage stored = upright.transformed(QTransform().rotate(-90));
        QByteArray jpeg;
        QBuffer buffer(&jpeg);
        QVERIFY(buffer.open(QIODevice::WriteOnly));
        QVERIFY(stored.save(&buffer, "JPEG", 95));
        buffer.close();
        QVERIFY(jpeg.startsWith("\xFF\xD8"));
        const QByteArray exif = QByteArray::fromHex(
            "FFE10022"                  // APP1, 34 bytes
            "457869660000"              // "Exif" and two zeros
            "4D4D002A00000008"          // big-endian TIFF, first entries at 8
            "0001"                      // one entry
            "011200030000000100060000"  // orientation, short, 1, value 6
            "00000000");                // no further entries
        const QByteArray bytes = jpeg.left(2) + exif + jpeg.mid(2);
        {
            QBuffer check;
            check.setData(bytes);
            QVERIFY(check.open(QIODevice::ReadOnly));
            QImageReader reader(&check);
            reader.setAutoTransform(true);
            QCOMPARE(reader.transformation(), QImageIOHandler::TransformationRotate90);
            const QImage read = reader.read();
            QCOMPARE(read.size(), QSize(300, 444));
            QVERIFY(qRed(read.pixel(150, 20)) > 150);
        }
        QString error;
        const QImage framed = halo::app::decodeArtwork(bytes, QSize(215, 323), 0.5, &error);
        QCOMPARE(framed.size(), QSize(215, 323));
        // A fifth of the way down is still in the red band, and as far up
        // from the bottom in the blue one.
        QVERIFY(qRed(framed.pixel(107, 60)) > 150);
        QVERIFY(qBlue(framed.pixel(107, 262)) > 150);
    }

    // A black logo would vanish on a dark ground: asked for with an ink, it
    // comes in that ink, its shape kept. Any other logo keeps its colours.
    void aBlackLogoComesInTheInkAskedFor() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const halo::app::LocalPictures pictures([&dir] { return QStringList{dir.path()}; });
        halo::app::ArtworkImageProvider provider(dir.filePath(QStringLiteral("cache")), pictures);
        const QString black = saveLogo(dir, QStringLiteral("black.png"), qRgb(3, 3, 3));
        const QString red = saveLogo(dir, QStringLiteral("red.png"), qRgb(120, 0, 0));

        const QImage inked = load(provider, QStringLiteral("100x50,inkf5f5f7/") + black);
        QCOMPARE(inked.pixel(10, 25), qRgb(0xf5, 0xf5, 0xf7));
        QCOMPARE(qAlpha(inked.pixel(90, 25)), 0);

        QCOMPARE(load(provider, QStringLiteral("100x50,inkf5f5f7/") + red).pixel(10, 25), qRgb(120, 0, 0));
        QCOMPARE(load(provider, QStringLiteral("100x50/") + black).pixel(10, 25), qRgb(3, 3, 3));
        QVERIFY(load(provider, QStringLiteral("100x50,inkzz/") + black).isNull());
    }

    void bytesThatAreNoPictureSaySo() {
        QString error;
        QVERIFY(halo::app::decodeArtwork(QByteArray("not a picture"), QSize(10, 10), 0.5, &error).isNull());
        QVERIFY(!error.isEmpty());
    }

    void deadLinksAreRememberedUpToTheirCapacity() {
        halo::app::DeadLinks dead;
        QVERIFY(!dead.contains(QStringLiteral("https://a.test/1.jpg")));
        dead.add(QStringLiteral("https://a.test/1.jpg"));
        QVERIFY(dead.contains(QStringLiteral("https://a.test/1.jpg")));
        QVERIFY(!dead.contains(QStringLiteral("https://a.test/2.jpg")));
        for (qsizetype i = 0; i < halo::app::DeadLinks::kCapacity + 10; ++i) {
            dead.add(QStringLiteral("https://b.test/%1.jpg").arg(i));
        }
        // Full: later links are not kept, earlier ones still are.
        QVERIFY(dead.contains(QStringLiteral("https://a.test/1.jpg")));
        QVERIFY(!dead.contains(
            QStringLiteral("https://b.test/%1.jpg").arg(halo::app::DeadLinks::kCapacity + 5)));
    }

    void aLinkThatIsNotAPictureFailsAtOnceTheNextTime() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("not-a-picture.jpg"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("<html>gone</html>");
        file.close();
        const halo::app::LocalPictures pictures([&dir] { return QStringList{dir.path()}; });
        halo::app::ArtworkImageProvider provider(dir.filePath(QStringLiteral("cache")), pictures);
        const QString id = QStringLiteral("10x10/") +
                           QString::fromLatin1(QUrl::toPercentEncoding(QUrl::fromLocalFile(path).toString()));
        const auto ask = [&provider, &id] {
            std::unique_ptr<QQuickImageResponse> response(provider.requestImageResponse(id, {}));
            QSignalSpy finished(response.get(), &QQuickImageResponse::finished);
            if (!finished.wait(3000)) {
                return QStringLiteral("no answer");
            }
            return response->errorString();
        };
        // The first time the bytes are read and refused as a picture...
        const QString first = ask();
        QVERIFY(!first.isEmpty());
        QVERIFY(first != QStringLiteral("not a picture address"));
        // ...the second time the link is known dead and nothing is read.
        QCOMPARE(ask(), QStringLiteral("not a picture address"));
    }

    void aFileOutsideTheAllowedFoldersIsNeverRead() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const halo::app::LocalPictures pictures(
            [&dir] { return QStringList{dir.filePath(QStringLiteral("allowed"))}; });
        halo::app::ArtworkImageProvider provider(dir.filePath(QStringLiteral("cache")), pictures);
        const QString other = dir.filePath(QStringLiteral("other.png"));
        for (const QString& link : {QUrl::fromLocalFile(other).toString(),
                                    QStringLiteral("file://elsewhere.test/share/poster.png")}) {
            std::unique_ptr<QQuickImageResponse> response(provider.requestImageResponse(
                QStringLiteral("10x10/") + QString::fromLatin1(QUrl::toPercentEncoding(link)), {}));
            QSignalSpy finished(response.get(), &QQuickImageResponse::finished);
            QVERIFY(finished.wait(3000));
            QCOMPARE(response->errorString(), QStringLiteral("not a picture address"));
        }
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

QTEST_MAIN(AreaScaleTest)
#include "tst_area_scale.moc"
