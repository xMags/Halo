#include "auth/AccountPicture.h"

#include <QBuffer>
#include <QByteArray>
#include <QImage>
#include <QTest>

namespace {

QByteArray encoded(const QImage& image, const char* format) {
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, format);
    return bytes;
}

QImage square(int side) {
    QImage image(side, side, QImage::Format_RGB32);
    image.fill(Qt::darkCyan);
    return image;
}

class AccountPictureTest : public QObject {
    Q_OBJECT

private slots:
    void keepsPicturesWithinBounds() {
        using halo::app::AccountPicture;
        QCOMPARE(AccountPicture::pictureFormat(encoded(square(96), "PNG")), QStringLiteral("png"));
        QCOMPARE(AccountPicture::pictureFormat(encoded(square(96), "JPG")), QStringLiteral("jpg"));
    }

    void refusesWhatIsNotAPicture() {
        using halo::app::AccountPicture;
        QVERIFY(AccountPicture::pictureFormat({}).isEmpty());
        QVERIFY(AccountPicture::pictureFormat("<html>not a picture</html>").isEmpty());
        // A real header with nothing after it does not decode.
        QVERIFY(AccountPicture::pictureFormat(encoded(square(96), "PNG").left(40)).isEmpty());
    }

    void refusesOversizedPictures() {
        using halo::app::AccountPicture;
        const int side = AccountPicture::kMaximumSide + 1;
        QImage wide(side, 1, QImage::Format_RGB32);
        wide.fill(Qt::black);
        QVERIFY(AccountPicture::pictureFormat(encoded(wide, "PNG")).isEmpty());
        QVERIFY(AccountPicture::pictureFormat(QByteArray(AccountPicture::kMaximumBytes + 1, 'x')).isEmpty());
    }
};

}  // namespace

QTEST_GUILESS_MAIN(AccountPictureTest)
#include "tst_account_picture.moc"
