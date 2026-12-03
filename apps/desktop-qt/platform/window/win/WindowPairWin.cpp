#include "window/win/WindowPairWin.h"

#include <QCoreApplication>
#include <QEvent>
#include <QTimer>
#include <QVariant>
#include <qt_windows.h>

#include <dwmapi.h>

namespace halo::platform {

namespace {

constexpr QSize kMinimumSize{640, 400};

HWND asWindowHandle(quintptr id) {
    // Qt hands an HWND around as an integer id.
    return reinterpret_cast<HWND>(id);
}

/// The host's client area in screen coordinates.
RECT clientRectOnScreen(HWND window) {
    RECT client{};
    GetClientRect(window, &client);
    POINT origin{0, 0};
    ClientToScreen(window, &origin);
    return {origin.x, origin.y, origin.x + client.right, origin.y + client.bottom};
}

/// Removes the caption from the non-client area while keeping the frame's
/// left, right and bottom borders, which is what keeps the native shadow,
/// snapping and resize behaviour. Returns false to leave the message alone.
bool extendClientOverCaption(const MSG& message, qintptr* result) {
    if (message.wParam == FALSE) {
        return false;
    }
    // Fullscreen drops the caption style; nothing to remove then.
    const LONG_PTR style = GetWindowLongPtrW(message.hwnd, GWL_STYLE);
    if ((style & WS_CAPTION) != WS_CAPTION) {
        return false;
    }

    // WM_NCCALCSIZE carries its parameter block in lParam.
    auto* const params = reinterpret_cast<NCCALCSIZE_PARAMS*>(message.lParam);
    const LONG proposedTop = params->rgrc[0].top;
    const LRESULT defaultResult =
        DefWindowProcW(message.hwnd, message.message, message.wParam, message.lParam);
    if (defaultResult != 0) {
        *result = defaultResult;
        return true;
    }

    params->rgrc[0].top = proposedTop;
    // A maximized window hangs over the screen edge by its frame thickness;
    // without this the top of the client area would be cut off.
    if (IsZoomed(message.hwnd) != FALSE) {
        const UINT dpi = GetDpiForWindow(message.hwnd);
        params->rgrc[0].top += GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) +
                               GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
    }
    *result = 0;
    return true;
}

}  // namespace

WindowPairWin::WindowPairWin(const QString& title, const QSize& initialSize) {
    host_.setTitle(title);
    host_.setMinimumSize(kMinimumSize);
    host_.resize(initialSize);
    host_.create();
    hostId_ = static_cast<quintptr>(host_.winId());

    QCoreApplication::instance()->installNativeEventFilter(this);
    // The frame was measured before the filter existed; measure it again.
    SetWindowPos(asWindowHandle(hostId_), nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);

    connect(&host_, &QWindow::windowStateChanged, this, [this] {
        applyCornerStyle();
        emit stateChanged();
    });
}

WindowPairWin::~WindowPairWin() {
    QCoreApplication::instance()->removeNativeEventFilter(this);
}

quintptr WindowPairWin::hostWindowId() const {
    return hostId_;
}

void WindowPairWin::attachInterface(QWindow& interfaceWindow) {
    interface_ = &interfaceWindow;
    interfaceWindow.setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    // Owned by the host: always above it, minimized and restored with it, and
    // without a taskbar entry of its own.
    interfaceWindow.setTransientParent(&host_);
    interfaceWindow.create();
    interfaceId_ = static_cast<quintptr>(interfaceWindow.winId());
    interfaceWindow.installEventFilter(this);
    applyCornerStyle();
}

void WindowPairWin::show() {
    host_.show();
    if (!interface_) {
        return;
    }
    alignInterface();
    interface_->show();
    alignInterface();
    activateInterface();
}

void WindowPairWin::showOffScreen() {
    offScreen_ = true;
    // Qt's Windows platform reads this to show with SW_SHOWNOACTIVATE.
    host_.setProperty("_q_showWithoutActivating", QVariant(true));
    const int right = GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN);
    const int top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    constexpr int kGap = 64;
    SetWindowPos(asWindowHandle(hostId_), nullptr, right + kGap, top, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    host_.show();
    if (!interface_) {
        return;
    }
    interface_->setProperty("_q_showWithoutActivating", QVariant(true));
    alignInterface();
    interface_->show();
    alignInterface();
}

bool WindowPairWin::maximized() const {
    return host_.windowStates().testFlag(Qt::WindowMaximized);
}

bool WindowPairWin::fullscreen() const {
    return host_.windowStates().testFlag(Qt::WindowFullScreen);
}

void WindowPairWin::setMaximized(bool maximized) {
    host_.setWindowStates(host_.windowStates().setFlag(Qt::WindowMaximized, maximized));
}

void WindowPairWin::setFullscreen(bool fullscreen) {
    // Keeps the maximized flag, so leaving fullscreen returns to a maximized
    // window when it was one.
    host_.setWindowStates(host_.windowStates().setFlag(Qt::WindowFullScreen, fullscreen));
}

void WindowPairWin::setHostFrame(const QRect& frame) {
    SetWindowPos(asWindowHandle(hostId_), nullptr, frame.x(), frame.y(), frame.width(),
                 frame.height(), SWP_NOZORDER | SWP_NOACTIVATE);
}

QSize WindowPairWin::videoAreaPixelSize() const {
    RECT client{};
    GetClientRect(asWindowHandle(hostId_), &client);
    return {client.right, client.bottom};
}

bool WindowPairWin::surfacesAligned() const {
    if (!interface_) {
        return false;
    }
    const RECT expected = clientRectOnScreen(asWindowHandle(hostId_));
    RECT actual{};
    GetWindowRect(asWindowHandle(interfaceId_), &actual);
    return EqualRect(&expected, &actual) != FALSE;
}

void WindowPairWin::startMove() {
    static_cast<void>(host_.startSystemMove());
}

void WindowPairWin::startResize(int edges) {
    static_cast<void>(host_.startSystemResize(Qt::Edges::fromInt(edges)));
}

void WindowPairWin::showSystemMenu() {
    const HWND window = asWindowHandle(hostId_);
    const HMENU menu = GetSystemMenu(window, FALSE);
    POINT cursor{};
    if (menu == nullptr || !GetCursorPos(&cursor)) {
        return;
    }
    // The menu's items follow the window's state (Restore is greyed when
    // normal, Maximize when maximized): the system keeps them right.
    const UINT command = static_cast<UINT>(TrackPopupMenu(
        menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, cursor.x, cursor.y, 0, window, nullptr));
    if (command != 0) {
        PostMessageW(window, WM_SYSCOMMAND, command, 0);
    }
}

void WindowPairWin::minimize() {
    host_.showMinimized();
}

void WindowPairWin::toggleMaximized() {
    setMaximized(!maximized());
}

void WindowPairWin::toggleFullscreen() {
    setFullscreen(!fullscreen());
}

void WindowPairWin::requestClose() {
    emit closeRequested();
}

bool WindowPairWin::nativeEventFilter(const QByteArray& /*eventType*/, void* message,
                                      qintptr* result) {
    // On Windows Qt always passes a MSG here.
    const MSG& native = *static_cast<const MSG*>(message);

    if (interfaceId_ != 0 && native.hwnd == asWindowHandle(interfaceId_)) {
        // Activating the interface window (a click, Alt+Tab) must bring the
        // video with it: keep the host directly beneath.
        if (native.message == WM_ACTIVATE && LOWORD(native.wParam) != WA_INACTIVE) {
            SetWindowPos(asWindowHandle(hostId_), native.hwnd, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
        return false;
    }
    if (native.hwnd != asWindowHandle(hostId_)) {
        return false;
    }

    switch (native.message) {
    case WM_NCCALCSIZE:
        return extendClientOverCaption(native, result);
    case WM_WINDOWPOSCHANGED:
        // Inside the host's own message, so the interface window moves in
        // the same step and not a frame later.
        alignInterface();
        emit videoAreaChanged();
        return false;
    case WM_ENTERSIZEMOVE:
        inSizeMove_ = true;
        return false;
    case WM_EXITSIZEMOVE:
        inSizeMove_ = false;
        activateInterface();
        return false;
    case WM_ACTIVATE:
        // The taskbar and Alt+Tab activate the host, which shows nothing to
        // type into. Hand focus on, once this message has been dealt with.
        if (LOWORD(native.wParam) != WA_INACTIVE && !inSizeMove_) {
            QTimer::singleShot(0, this, &WindowPairWin::activateInterface);
        }
        return false;
    case WM_CLOSE:
        emit closeRequested();
        *result = 0;
        return true;
    default:
        return false;
    }
}

bool WindowPairWin::eventFilter(QObject* watched, QEvent* event) {
    // Alt+F4 on the interface window closes the app, not just that window.
    if (watched == interface_ && event->type() == QEvent::Close) {
        event->ignore();
        emit closeRequested();
        return true;
    }
    return WindowPair::eventFilter(watched, event);
}

void WindowPairWin::alignInterface() {
    if (!interface_ || interfaceId_ == 0) {
        return;
    }
    const HWND host = asWindowHandle(hostId_);
    if (IsIconic(host) != FALSE) {
        return;
    }
    const RECT area = clientRectOnScreen(host);
    SetWindowPos(asWindowHandle(interfaceId_), nullptr, area.left, area.top, area.right - area.left,
                 area.bottom - area.top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

void WindowPairWin::activateInterface() {
    if (!interface_ || !interface_->isVisible() || inSizeMove_ || offScreen_) {
        return;
    }
    if (IsIconic(asWindowHandle(hostId_)) != FALSE) {
        return;
    }
    interface_->requestActivate();
}

void WindowPairWin::applyCornerStyle() {
    if (!interface_ || interfaceId_ == 0) {
        return;
    }
    // Windows 11 rounds the framed host by itself; the frameless interface
    // window has to ask, or its square corners would poke out. Neither is
    // rounded when the pair fills the screen. Older Windows refuses the
    // attribute and keeps square corners on both, which still match.
    const bool fillsScreen = maximized() || fullscreen();
    const DWM_WINDOW_CORNER_PREFERENCE corners = fillsScreen ? DWMWCP_DONOTROUND : DWMWCP_ROUND;
    static_cast<void>(DwmSetWindowAttribute(
        asWindowHandle(interfaceId_), DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners)));
}

std::unique_ptr<WindowPair> createWindowPair(const QString& title, const QSize& initialSize) {
    return std::make_unique<WindowPairWin>(title, initialSize);
}

}  // namespace halo::platform
