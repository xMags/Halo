#include "window/WindowPair.h"

#include <QSignalSpy>
#include <QTest>

class WindowPairTest : public QObject {
    Q_OBJECT

private slots:
    void hostExistsBeforeAnythingIsShown() {
        const auto pair = halo::platform::createWindowPair(QStringLiteral("test"), QSize(800, 600));
        QVERIFY(pair != nullptr);
        // mpv is given this id at construction, before any window is shown.
        QVERIFY(pair->hostWindowId() != 0);
        QVERIFY(!pair->fullscreen());
        QVERIFY(!pair->maximized());
    }

    void closeButtonAsksInsteadOfClosing() {
        const auto pair = halo::platform::createWindowPair(QStringLiteral("test"), QSize(800, 600));
        QSignalSpy asked(pair.get(), &halo::platform::WindowPair::closeRequested);
        pair->requestClose();
        QCOMPARE(asked.count(), 1);
    }
};

QTEST_MAIN(WindowPairTest)
#include "tst_window_pair.moc"
