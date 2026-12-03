#include "icons/IconImageProvider.h"

#include <QColor>
#include <QImage>
#include <QTest>

namespace {

/// How many pixels are close to `colour` and mostly opaque.
int countPixels(const QImage& image, const QColor& colour) {
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor pixel = image.pixelColor(x, y);
            if (pixel.alpha() > 200 && qAbs(pixel.red() - colour.red()) < 24 &&
                qAbs(pixel.green() - colour.green()) < 24 &&
                qAbs(pixel.blue() - colour.blue()) < 24) {
                ++count;
            }
        }
    }
    return count;
}

int countVisible(const QImage& image) {
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            count += qAlpha(image.pixel(x, y)) > 0 ? 1 : 0;
        }
    }
    return count;
}

}  // namespace

class IconsTest : public QObject {
    Q_OBJECT

private slots:
    void drawsAGlyphInTheAskedColourAndSize() {
        halo::app::IconImageProvider provider;
        QSize size;
        const QImage image = provider.requestImage(QStringLiteral("fluent/home?color=%23ff0000"),
                                                   &size, QSize(40, 40));
        QCOMPARE(size, QSize(40, 40));
        QCOMPARE(image.size(), QSize(40, 40));
        QVERIFY(countPixels(image, QColor(255, 0, 0)) > 40);
        // An outline, not a filled square.
        QVERIFY(countVisible(image) < 40 * 40 / 2);
    }

    void appliesTheColoursAlpha() {
        halo::app::IconImageProvider provider;
        const QImage image = provider.requestImage(
            QStringLiteral("fluent/radioBullet?color=%2380ffffff"), nullptr, QSize(40, 40));
        const int alpha = qAlpha(image.pixel(20, 20));
        QVERIFY2(alpha > 110 && alpha < 145, qPrintable(QString::number(alpha)));
    }

    void drawsThePlayerSet() {
        halo::app::IconImageProvider provider;
        const QImage image = provider.requestImage(QStringLiteral("player/pause?color=%2300ff00"),
                                                   nullptr, QSize(32, 32));
        QVERIFY(countPixels(image, QColor(0, 255, 0)) > 40);
    }

    void drawsTheMarkInBothInks() {
        halo::app::IconImageProvider provider;
        const QImage image = provider.requestImage(
            QStringLiteral("mark?accent=%230000ff&ink=%23ff0000"), nullptr, QSize(128, 128));
        QVERIFY(countPixels(image, QColor(0, 0, 255)) > 500);
        QVERIFY(countPixels(image, QColor(255, 0, 0)) > 200);
        // The corners stay clear: the mark sits on any surface.
        QCOMPARE(qAlpha(image.pixel(0, 0)), 0);
    }

    void unknownOrUnsafeNamesDrawNothing_data() {
        QTest::addColumn<QString>("id");
        QTest::newRow("missing") << QStringLiteral("fluent/doesNotExist?color=%23ffffff");
        QTest::newRow("traversal") << QStringLiteral("fluent/../../Main?color=%23ffffff");
        QTest::newRow("no set") << QStringLiteral("home?color=%23ffffff");
    }

    void unknownOrUnsafeNamesDrawNothing() {
        QFETCH(QString, id);
        halo::app::IconImageProvider provider;
        const QImage image = provider.requestImage(id, nullptr, QSize(16, 16));
        QCOMPARE(image.size(), QSize(16, 16));
        QCOMPARE(countVisible(image), 0);
    }
};

QTEST_MAIN(IconsTest)
#include "tst_icons.moc"
