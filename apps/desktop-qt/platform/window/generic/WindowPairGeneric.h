#pragma once

#include "window/WindowPair.h"

#include <QPointer>
#include <QWindow>

namespace halo::platform {

/// Implementation for systems where the host keeps the system's own title
/// bar (Linux under X11). The interface window follows the host's geometry
/// through Qt's own move and resize events.
class WindowPairGeneric final : public WindowPair {
    Q_OBJECT

public:
    WindowPairGeneric(const QString& title, const QSize& initialSize);

    [[nodiscard]] quintptr hostWindowId() const override;
    void attachInterface(QWindow& interfaceWindow) override;
    void show() override;
    void showOffScreen() override;

    [[nodiscard]] bool maximized() const override;
    [[nodiscard]] bool fullscreen() const override;
    [[nodiscard]] bool drawsTitleBar() const override { return false; }

    void setMaximized(bool maximized) override;
    void setFullscreen(bool fullscreen) override;
    void setHostFrame(const QRect& frame) override;

    [[nodiscard]] QSize videoAreaPixelSize() const override;
    [[nodiscard]] bool surfacesAligned() const override;

    /// The system's title bar moves and resizes the host; these do nothing.
    void startMove() override {}
    void startResize(int /*edges*/) override {}
    void minimize() override;
    void toggleMaximized() override;
    void toggleFullscreen() override;
    void requestClose() override;

    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void alignInterface();

    QWindow host_;
    QPointer<QWindow> interface_;
};

}  // namespace halo::platform
