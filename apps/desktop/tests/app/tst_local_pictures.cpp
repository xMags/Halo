#include "art/LocalPictures.h"
#include "downloads/Containment.h"

#include <QDir>
#include <QImage>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using halo::app::LocalFileInterceptor;
using halo::app::LocalPictures;
using Qt::Literals::StringLiterals::operator""_s;

// Pictures come from this PC only out of the app's own folders: an add-on's
// `file:` address, local or on a share, is refused before anything opens it.
class LocalPicturesTest : public QObject {
    Q_OBJECT

private:
    QTemporaryDir dir_;
    QString inside_;
    QString outside_;

    [[nodiscard]] LocalPictures pictures() {
        return LocalPictures([this] {
            return halo::core::downloads::resolveRoots({dir_.filePath(u"downloads"_s)});
        });
    }

private slots:
    void initTestCase() {
        QVERIFY(dir_.isValid());
        QVERIFY(QDir(dir_.path()).mkpath(u"downloads/Film"_s));
        inside_ = dir_.filePath(u"downloads/Film/poster.png"_s);
        outside_ = dir_.filePath(u"elsewhere.png"_s);
        QImage picture(4, 4, QImage::Format_RGB32);
        picture.fill(Qt::red);
        QVERIFY(picture.save(inside_));
        QVERIFY(picture.save(outside_));
    }

    void onlyFilesInTheAllowedFoldersAreAllowed() {
        const LocalPictures allowed = pictures();
        QVERIFY(allowed.allows(QUrl::fromLocalFile(inside_)));
        QVERIFY(!allowed.allows(QUrl::fromLocalFile(outside_)));
        QVERIFY(!allowed.allows(QUrl(u"file://elsewhere.test/share/poster.png"_s)));
        QVERIFY(!allowed.allows(QUrl(u"file:///C:/Windows/win.ini"_s)));
        QVERIFY(!allowed.allows(QUrl(u"https://cdn.test/poster.png"_s)));
        QVERIFY(!allowed.allows(QUrl(u"file:poster.png"_s)));
        QVERIFY(!LocalPictures({}).allows(QUrl::fromLocalFile(inside_)));
    }

    void anImageIsGivenOnlyAllowedFiles_data() {
        QTest::addColumn<QString>("source");
        QTest::addColumn<bool>("loads");
        QTest::newRow("saved poster") << QUrl::fromLocalFile(inside_).toString() << true;
        QTest::newRow("other file") << QUrl::fromLocalFile(outside_).toString() << false;
        QTest::newRow("share") << u"file://elsewhere.test/share/poster.png"_s << false;
    }

    void anImageIsGivenOnlyAllowedFiles() {
        QFETCH(QString, source);
        QFETCH(bool, loads);
        const LocalPictures allowed = pictures();
        LocalFileInterceptor interceptor(allowed);
        QQmlEngine engine;
        engine.addUrlInterceptor(&interceptor);
        if (!loads) {
            QTest::ignoreMessage(QtWarningMsg,
                                 QRegularExpression(uR"(Protocol "" is unknown)"_s));
        }
        QQmlComponent component(&engine);
        component.setData(R"(
import QtQuick
Image {
    property string link
    source: link
}
)",
                          QUrl());
        std::unique_ptr<QObject> image(
            component.createWithInitialProperties({{u"link"_s, source}}));
        QVERIFY2(image, qPrintable(component.errorString()));
        // Ready is 1, Error 3. A refused file reaches the image as an empty
        // address, so the error is about that, never about the file.
        if (loads) {
            QTRY_COMPARE(image->property("status").toInt(), 1);
        } else {
            QTRY_COMPARE(image->property("status").toInt(), 3);
        }
        engine.removeUrlInterceptor(&interceptor);
    }
};

QTEST_MAIN(LocalPicturesTest)
#include "tst_local_pictures.moc"
