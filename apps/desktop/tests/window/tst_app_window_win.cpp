#include "window/AppWindow.h"

#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QtGlobal>
#include <QList>
#include <QRect>
#include <QTest>
#include <QWindow>

#include <qt_windows.h>

namespace {

/// Every outer rectangle the window is given, in the order Windows applies
/// them, while it is installed.
class FrameRecorder final : public QAbstractNativeEventFilter {
public:
    explicit FrameRecorder(HWND window) : window_(window) {
        QCoreApplication::instance()->installNativeEventFilter(this);
    }
    ~FrameRecorder() override { QCoreApplication::instance()->removeNativeEventFilter(this); }
    FrameRecorder(const FrameRecorder&) = delete;
    FrameRecorder& operator=(const FrameRecorder&) = delete;

    bool nativeEventFilter(const QByteArray& /*eventType*/, void* message,
                           qintptr* /*result*/) override {
        const MSG& native = *static_cast<const MSG*>(message);
        if (native.hwnd != window_ || native.message != WM_WINDOWPOSCHANGED) {
            return false;
        }
        const auto* const pos = reinterpret_cast<const WINDOWPOS*>(native.lParam);
        if ((pos->flags & SWP_NOSIZE) == 0) {
            frames.append(QRect(pos->x, pos->y, pos->cx, pos->cy));
        }
        return false;
    }

    QList<QRect> frames;

private:
    HWND window_;
};

QRect monitorRect(HWND window) {
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info);
    return QRect(QPoint(info.rcMonitor.left, info.rcMonitor.top),
                 QPoint(info.rcMonitor.right - 1, info.rcMonitor.bottom - 1));
}

QRect windowRect(HWND window) {
    RECT rect{};
    GetWindowRect(window, &rect);
    return QRect(QPoint(rect.left, rect.top), QPoint(rect.right - 1, rect.bottom - 1));
}

}  // namespace

class AppWindowWinTest : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        // These put a real window on the desktop, fullscreen included, which
        // no check run may do; run them on purpose.
        if (qEnvironmentVariable("HALO_DESKTOP_TESTS") != QStringLiteral("1")) {
            QSKIP("shows a window on the desktop; set HALO_DESKTOP_TESTS=1 to run");
        }
    }

    void init() {
        frame_ = halo::platform::createAppWindow(QStringLiteral("test"), QSize(800, 600));
        window_ = std::make_unique<QWindow>();
        frame_->attach(*window_);
        handle_ = reinterpret_cast<HWND>(window_->winId());
        frame_->show();
        QVERIFY(QTest::qWaitForWindowExposed(window_.get()));
        frame_->setFrame(QRect(120, 120, 900, 600));
        QTest::qWait(50);
        normal_ = windowRect(handle_);
    }

    void cleanup() {
        window_.reset();
        frame_.reset();
    }

    void liveResizePublishesClientSizeBeforeTheFrameMoves() {
        FrameRecorder recorder(handle_);
        QList<QSize> earlySizes;
        const auto link = connect(frame_.get(), &halo::platform::AppWindow::physicalSizeChanged,
                                  this, [this, &recorder, &earlySizes] {
                                      if (recorder.frames.isEmpty()) {
                                          earlySizes.append(frame_->physicalSize());
                                      }
                                  });
        // Drive Windows' sizing messages without moving the user's pointer.
        SendMessageW(handle_, WM_ENTERSIZEMOVE, 0, 0);
        frame_->setFrame(normal_.adjusted(0, 0, 151, 53));
        SendMessageW(handle_, WM_EXITSIZEMOVE, 0, 0);
        disconnect(link);

        RECT client{};
        QVERIFY(GetClientRect(handle_, &client));
        const QSize actual(client.right - client.left, client.bottom - client.top);
        QVERIFY(!recorder.frames.isEmpty());
        QCOMPARE(earlySizes, QList<QSize>{actual});
        QCOMPARE(frame_->physicalSize(), actual);
    }

    void fullscreenFromNormalAndBack() {
        FrameRecorder recorder(handle_);
        frame_->setFullscreen(true);
        QTest::qWait(300);
        QVERIFY(frame_->fullscreen());
        QCOMPARE(recorder.frames, QList<QRect>{monitorRect(handle_)});
        recorder.frames.clear();

        frame_->setFullscreen(false);
        QTest::qWait(300);
        QVERIFY(!frame_->fullscreen());
        QCOMPARE(recorder.frames, QList<QRect>{normal_});
        QCOMPARE(windowRect(handle_), normal_);
    }

    void fullscreenFromMaximizedAndBack() {
        frame_->setMaximized(true);
        QTest::qWait(400);
        QVERIFY(frame_->maximized());
        const QRect maximized = windowRect(handle_);

        FrameRecorder recorder(handle_);
        frame_->setFullscreen(true);
        QTest::qWait(300);
        QVERIFY(frame_->fullscreen());
        QVERIFY(frame_->maximized());
        QCOMPARE(recorder.frames, QList<QRect>{monitorRect(handle_)});
        recorder.frames.clear();

        // Straight back to maximized, never through the normal size.
        frame_->setFullscreen(false);
        QTest::qWait(400);
        QVERIFY(!frame_->fullscreen());
        QVERIFY(frame_->maximized());
        QCOMPARE(recorder.frames, QList<QRect>{maximized});
        QCOMPARE(windowRect(handle_), maximized);

        // Restoring still returns to the size it had before maximizing.
        frame_->setMaximized(false);
        QTest::qWait(400);
        QCOMPARE(windowRect(handle_), normal_);
    }

    void minimizedInFullscreenComesBackFullscreen() {
        frame_->setMaximized(true);
        QTest::qWait(400);
        frame_->setFullscreen(true);
        QTest::qWait(300);
        frame_->minimize();
        QTest::qWait(400);
        QVERIFY(IsIconic(handle_) != FALSE);

        ShowWindow(handle_, SW_RESTORE);
        QTest::qWait(400);
        QVERIFY(frame_->fullscreen());
        QCOMPARE(windowRect(handle_), monitorRect(handle_));
    }

private:
    std::unique_ptr<halo::platform::AppWindow> frame_;
    std::unique_ptr<QWindow> window_;
    HWND handle_ = nullptr;
    QRect normal_;
};

QTEST_MAIN(AppWindowWinTest)
#include "tst_app_window_win.moc"
