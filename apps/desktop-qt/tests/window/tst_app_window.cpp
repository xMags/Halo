#include "window/AppWindow.h"

#include <QSignalSpy>
#include <QTest>
#include <QWindow>

class AppWindowTest : public QObject {
    Q_OBJECT

private slots:
    void attachTakesTitleAndSize() {
        const auto frame = halo::platform::createAppWindow(QStringLiteral("test"), QSize(800, 600));
        QWindow window;
        frame->attach(window);
        QCOMPARE(window.title(), QStringLiteral("test"));
        QCOMPARE(window.size(), QSize(800, 600));
        QVERIFY(!frame->fullscreen());
        QVERIFY(!frame->maximized());
    }

    void closeButtonAsksInsteadOfClosing() {
        const auto frame = halo::platform::createAppWindow(QStringLiteral("test"), QSize(800, 600));
        QSignalSpy asked(frame.get(), &halo::platform::AppWindow::closeRequested);
        frame->requestClose();
        QCOMPARE(asked.count(), 1);
    }

    void closingTheWindowAsksInsteadOfClosing() {
        const auto frame = halo::platform::createAppWindow(QStringLiteral("test"), QSize(800, 600));
        QWindow window;
        frame->attach(window);
        // A real window, as the app's always is: closing one that was never
        // created needs no close event on some platforms.
        window.create();
        QSignalSpy asked(frame.get(), &halo::platform::AppWindow::closeRequested);
        QVERIFY(!window.close());
        QCOMPARE(asked.count(), 1);
    }
};

QTEST_MAIN(AppWindowTest)
#include "tst_app_window.moc"
