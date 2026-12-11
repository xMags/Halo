#include "art/SidecarPictures.h"

#include <QBuffer>
#include <QImage>
#include <QTest>

using halo::app::SidecarPictures;
using halo::core::downloads::SidecarKind;

namespace {

QByteArray encoded(const QImage& image, const char* format) {
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, format);
    return bytes;
}

}  // namespace

// What is saved beside a video is decoded, scaled and encoded afresh.
class SidecarPicturesTest : public QObject {
    Q_OBJECT

private slots:
    void aWideBackdropIsSavedAsAJpegAtMostCardWidth() {
        QImage wide(2000, 1125, QImage::Format_ARGB32);
        wide.fill(Qt::darkCyan);
        const auto saved = SidecarPictures().reencode(encoded(wide, "PNG"), SidecarKind::Art);
        QVERIFY(saved.has_value());
        QVERIFY(saved->startsWith("\xFF\xD8"));
        const QImage back = QImage::fromData(*saved);
        QCOMPARE(back.width(), 1280);
        QCOMPARE(back.height(), 720);
    }

    void aLogoKeepsItsTransparencyAsAPng() {
        QImage logo(400, 120, QImage::Format_ARGB32);
        logo.fill(Qt::transparent);
        const auto saved = SidecarPictures().reencode(encoded(logo, "PNG"), SidecarKind::Logo);
        QVERIFY(saved.has_value());
        QVERIFY(saved->startsWith("\x89PNG"));
        const QImage back = QImage::fromData(*saved);
        QCOMPARE(back.width(), 400);
        QVERIFY(back.hasAlphaChannel());
    }

    void bytesThatAreNoPictureAreRefused() {
        QVERIFY(!SidecarPictures().reencode("<html>not found</html>", SidecarKind::Art));
        QVERIFY(!SidecarPictures().reencode(QByteArray(), SidecarKind::Logo));
    }
};

QTEST_GUILESS_MAIN(SidecarPicturesTest)
#include "tst_sidecar_pictures.moc"
