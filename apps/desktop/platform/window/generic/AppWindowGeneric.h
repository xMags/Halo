#pragma once

#include "window/AppWindow.h"
#include "window/generic/CaptionLayout.h"

#include <QPointer>
#include <QWindow>

namespace halo::platform {

/// Everywhere but Windows: a frameless window whose whole frame the app draws
/// (see `AppWindow`), moved and resized by the system on the app's request.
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
    [[nodiscard]] bool drawsTitleBar() const override { return true; }
    [[nodiscard]] bool drawsFrame() const override { return true; }
    [[nodiscard]] QStringList captionButtons() const override { return captionLayout_.buttons; }
    [[nodiscard]] bool captionButtonsLeading() const override { return captionLayout_.leading; }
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
    CaptionLayout captionLayout_;
    QPointer<QWindow> window_;
};

}  // namespace halo::platform
