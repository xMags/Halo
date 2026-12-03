#pragma once

#include "window/WindowPair.h"

#include <QAbstractNativeEventFilter>
#include <QPointer>
#include <QWindow>

namespace halo::platform {

/// Windows implementation. The host keeps its native frame (shadow, snapping,
/// resize borders, animations) but gives its caption area to the client, so
/// the app can draw the title bar. The interface window follows the host from
/// inside the host's own position messages, so the two never show a frame
/// apart.
class WindowPairWin final : public WindowPair, public QAbstractNativeEventFilter {
    Q_OBJECT

public:
    WindowPairWin(const QString& title, const QSize& initialSize);
    ~WindowPairWin() override;

    [[nodiscard]] quintptr hostWindowId() const override;
    void attachInterface(QWindow& interfaceWindow) override;
    void show() override;
    void showOffScreen() override;

    [[nodiscard]] bool maximized() const override;
    [[nodiscard]] bool fullscreen() const override;
    [[nodiscard]] bool drawsTitleBar() const override { return true; }

    void setMaximized(bool maximized) override;
    void setFullscreen(bool fullscreen) override;
    void setHostFrame(const QRect& frame) override;

    [[nodiscard]] QSize videoAreaPixelSize() const override;
    [[nodiscard]] bool surfacesAligned() const override;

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
    /// Puts the interface window exactly over the host's client area.
    void alignInterface();
    void activateInterface();
    void applyCornerStyle();

    QWindow host_;
    QPointer<QWindow> interface_;
    /// Native handles, read once after creation: asking a QWindow for its id
    /// from inside a native message could create or re-enter the window.
    quintptr hostId_ = 0;
    quintptr interfaceId_ = 0;
    /// True while Windows runs its modal move/size loop on the host; focus
    /// must not be pulled away from the host during it.
    bool inSizeMove_ = false;
    /// Set by `showOffScreen`: the pair never takes focus.
    bool offScreen_ = false;
};

}  // namespace halo::platform
