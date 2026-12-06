#pragma once

#include "window/AppWindow.h"

#include <QAbstractNativeEventFilter>
#include <QPointer>
#include <QWindow>

namespace halo::platform {

/// Windows implementation. The window keeps its native frame (shadow,
/// snapping, resize borders, animations) but gives its caption area to the
/// client, so the app can draw the title bar.
class AppWindowWin final : public AppWindow, public QAbstractNativeEventFilter {
    Q_OBJECT

public:
    AppWindowWin(const QString& title, const QSize& initialSize);
    ~AppWindowWin() override;
    AppWindowWin(const AppWindowWin&) = delete;
    AppWindowWin& operator=(const AppWindowWin&) = delete;

    void attach(QWindow& window) override;
    void show() override;
    void showOffScreen() override;
    void bringForward() override;
    [[nodiscard]] bool maximized() const override;
    [[nodiscard]] bool fullscreen() const override;
    [[nodiscard]] bool drawsTitleBar() const override { return true; }
    void setMaximized(bool maximized) override;
    void setFullscreen(bool fullscreen) override;
    void setFrame(const QRect& frame) override;
    void startMove() override;
    void startResize(int edges) override;
    void showSystemMenu() override;
    void minimize() override;
    void toggleMaximized() override;
    void toggleFullscreen() override;
    void requestClose() override;

    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    QString title_;
    QSize initialSize_;
    QPointer<QWindow> window_;
    /// The native handle, read once after creation: asking a QWindow for its
    /// id from inside a native message could create or re-enter the window.
    quintptr id_ = 0;
    bool filtering_ = false;
};

}  // namespace halo::platform
