#include "FakeBrowser.h"
#include "FakeTransport.h"
#include "auth/AccountPicture.h"
#include "auth/AppSession.h"

#include <QBuffer>
#include <QByteArray>
#include <QDir>
#include <QImage>
#include <QJsonObject>
#include <QTemporaryDir>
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

    // The picture is checked away from the page and kept; once the session
    // is signed out, it is not left on this PC.
    void aSignedOutAccountLeavesNoPictureBehind() {
        using halo::core::SessionManager;
        using halo::testing::FakeTransport;
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString folder = dir.filePath(QStringLiteral("account-picture"));
        const auto transport = std::make_shared<FakeTransport>();
        const QByteArray picture = encoded(square(96), "PNG");
        transport->fallback = [picture](const halo::core::HttpRequest& request) {
            const QString path = request.url.path();
            if (path.endsWith(QStringLiteral("/auth/me"))) {
                return FakeTransport::json(200, QJsonObject{{QStringLiteral("id"), QStringLiteral("u1")},
                                                            {QStringLiteral("username"), QStringLiteral("ana")},
                                                            {QStringLiteral("avatarVersion"), QStringLiteral("v1")}});
            }
            if (path.endsWith(QStringLiteral("/auth/avatar"))) {
                return FakeTransport::text(200, picture);
            }
            return FakeTransport::text(404, {});
        };
        halo::testing::FakeBrowser browser;
        SessionManager manager({QStringLiteral("https://halo.test"), transport,
                                std::make_shared<halo::core::MemorySecretStore>(), &browser, {}});
        halo::app::AppSession session(manager);
        halo::app::AccountPicture account(session, folder);
        manager.activate(SessionManager::Kind::Local);
        session.loadAccount();
        QTRY_VERIFY(!account.url().isEmpty());
        QCOMPARE(QDir(folder).entryList(QDir::Files).size(), 1);
        manager.signOut();
        QVERIFY(account.url().isEmpty());
        QVERIFY(QDir(folder).entryList(QDir::Files).isEmpty());
    }
};

}  // namespace

QTEST_GUILESS_MAIN(AccountPictureTest)
#include "tst_account_picture.moc"
