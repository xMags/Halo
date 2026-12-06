#pragma once

#include "window/AppWindow.h"

#include <QPointer>
#include <QWindow>

namespace halo::platform {

/// Everywhere but Windows: an ordinary window with the system's title bar.
class AppWindowGeneric final : public AppWindow {
    Q_OBJECT

public:
    AppWindowGeneric(const QString& title, const QSize& initialSize);

    void attach(QWindow& window) override;
    void show() override;
    void showOffScreen() override;
    void bringForward() override;
    [[nodiscard]] bool maximized() const override;
    [[nodiscard]] bool fullscreen() const override;
    [[nodiscard]] bool drawsTitleBar() const override { return false; }
    void setMaximized(bool maximized) override;
    void setFullscreen(bool fullscreen) override;
    void setFrame(const QRect& frame) override;
    void startMove() override;
    void startResize(int edges) override;
    void minimize() override;
    void toggleMaximized() override;
    void toggleFullscreen() override;
    void requestClose() override;

    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    /// The physical size: the logical size at the window's scale, which
    /// changes with either.
    void measure();

    QString title_;
    QSize initialSize_;
    QPointer<QWindow> window_;
};

}  // namespace halo::platform
