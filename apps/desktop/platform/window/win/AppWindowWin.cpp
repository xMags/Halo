#include "window/win/AppWindowWin.h"

#include <QCoreApplication>
#include <QEvent>
#include <qt_windows.h>

#include <dwmapi.h>

namespace halo::platform {

namespace {

constexpr QSize kMinimumSize{640, 400};

HWND asWindowHandle(quintptr id) {
    // Qt hands an HWND around as an integer id.
    return reinterpret_cast<HWND>(id);
}

}  // namespace

/// Removes the caption from the non-client area while keeping the frame's
/// left, right and bottom borders, which is what keeps the native shadow,
/// snapping and resize behaviour. Returns false to leave the message alone.
bool AppWindowWin::extendClientOverCaption(const MSG& message, qintptr* result) {
    // Only a sent message carries a result to answer with.
    if (result == nullptr || message.wParam == FALSE) {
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
    } else if (inSizeMove_ && !IsIconic(message.hwnd)) {
        // Halo's Qt kit draws the next frame as this message returns.
        // Give QML the same native size before that draw, even for a
        // one-pixel change that rounds to the same logical width.
        const RECT& client = params->rgrc[0];
        const QSize size(client.right - client.left, client.bottom - client.top);
        if (!size.isEmpty()) {
            setPhysicalSize(size);
        }
    }
    *result = 0;
    return true;
}

AppWindowWin::AppWindowWin(const QString& title, const QSize& initialSize)
    : title_(title), initialSize_(initialSize) {}

AppWindowWin::~AppWindowWin() {
    if (filtering_) {
        QCoreApplication::instance()->removeNativeEventFilter(this);
    }
}

void AppWindowWin::attach(QWindow& window) {
    window_ = &window;
    window.setTitle(title_);
    window.setMinimumSize(kMinimumSize);
    window.resize(initialSize_);
    window.create();
    id_ = static_cast<quintptr>(window.winId());
    applyBorderColor();
    window.installEventFilter(this);

    QCoreApplication::instance()->installNativeEventFilter(this);
    filtering_ = true;
    // The frame was measured before the filter existed; measure it again.
    SetWindowPos(asWindowHandle(id_), nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    connect(&window, &QWindow::windowStateChanged, this, &AppWindow::stateChanged);
    measureClient();
}

void AppWindowWin::measureClient() {
    RECT client{};
    if (GetClientRect(asWindowHandle(id_), &client)) {
        setPhysicalSize(QSize(client.right - client.left, client.bottom - client.top));
    }
}

void AppWindowWin::show() {
    if (!window_) {
        return;
    }
    window_->show();
    window_->requestActivate();
}

void AppWindowWin::bringForward() {
    if (!window_) {
        return;
    }
    const HWND handle = asWindowHandle(id_);
    // Restored to the size and place it had, maximised included.
    ShowWindow(handle, IsIconic(handle) != FALSE ? SW_RESTORE : SW_SHOW);
    // Allowed because the second launch handed over its right to do so
    // (`ActivationServer::notify`); otherwise Windows flashes the taskbar
    // button instead.
    SetForegroundWindow(handle);
    window_->requestActivate();
}

void AppWindowWin::showOffScreen() {
    if (!window_) {
        return;
    }
    // Past the desktop's right edge, at the bottom of the stack.
    const int right = GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN);
    const int top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    constexpr int kGap = 64;
    SetWindowPos(asWindowHandle(id_), HWND_BOTTOM, right + kGap, top, 0, 0,
                 SWP_NOSIZE | SWP_NOACTIVATE);
    // Shown activated once, with focus handed straight back to whatever had
    // it: a window Qt never saw active crashed inside Qt's Windows platform
    // while shutting down after video had played in it (showing with
    // `_q_showWithoutActivating` reproduced it every time; activating did
    // not).
    const HWND previous = GetForegroundWindow();
    window_->show();
    window_->requestActivate();
    if (previous != nullptr && previous != asWindowHandle(id_)) {
        // Allowed: this process is in the foreground at this moment.
        SetForegroundWindow(previous);
    }
}

bool AppWindowWin::maximized() const {
    // In fullscreen, what the window returns to.
    if (fullscreen_) {
        return savedPlacement_.showCmd == SW_SHOWMAXIMIZED;
    }
    return window_ && window_->windowStates().testFlag(Qt::WindowMaximized);
}

bool AppWindowWin::fullscreen() const {
    return fullscreen_;
}

void AppWindowWin::setMaximized(bool maximized) {
    if (!window_) {
        return;
    }
    // In fullscreen it changes only what leaving fullscreen returns to.
    if (fullscreen_) {
        savedPlacement_.showCmd = maximized ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
        emit stateChanged();
        return;
    }
    window_->setWindowStates(window_->windowStates().setFlag(Qt::WindowMaximized, maximized));
}

void AppWindowWin::setFullscreen(bool fullscreen) {
    if (!window_ || fullscreen == fullscreen_) {
        return;
    }
    const HWND handle = asWindowHandle(id_);
    if (fullscreen) {
        WINDOWPLACEMENT placement{};
        placement.length = sizeof(placement);
        MONITORINFO monitor{};
        monitor.cbSize = sizeof(monitor);
        if (GetWindowPlacement(handle, &placement) == FALSE ||
            GetMonitorInfoW(MonitorFromWindow(handle, MONITOR_DEFAULTTONEAREST), &monitor) ==
                FALSE) {
            return;
        }
        // A minimized window comes back to the state it had before.
        if (placement.showCmd == SW_SHOWMINIMIZED) {
            placement.showCmd =
                (placement.flags & WPF_RESTORETOMAXIMIZED) != 0 ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
        } else if (placement.showCmd != SW_SHOWMAXIMIZED) {
            placement.showCmd = SW_SHOWNORMAL;
        }
        savedPlacement_ = placement;
        savedStyle_ = GetWindowLongPtrW(handle, GWL_STYLE);
        fullscreen_ = true;
        // No frame, and not maximized: a maximized window would be put back
        // on the work area (taskbar showing) when restored from minimized.
        SetWindowLongPtrW(handle, GWL_STYLE,
                          savedStyle_ & ~(WS_CAPTION | WS_THICKFRAME | WS_MAXIMIZEBOX | WS_MAXIMIZE));
        const RECT& area = monitor.rcMonitor;
        SetWindowPos(handle, HWND_TOP, area.left, area.top, area.right - area.left,
                     area.bottom - area.top, SWP_FRAMECHANGED | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
        emit stateChanged();
        return;
    }
    fullscreen_ = false;
    SetWindowLongPtrW(handle, GWL_STYLE, savedStyle_ & ~WS_MAXIMIZE);
    if (savedPlacement_.showCmd == SW_SHOWMAXIMIZED) {
        // Maximized straight from fullscreen. The saved placement goes back
        // only after: put on a window that is not maximized, it would first
        // move the window to its normal size.
        ShowWindow(handle, SW_MAXIMIZE);
        SetWindowPlacement(handle, &savedPlacement_);
    } else {
        SetWindowPlacement(handle, &savedPlacement_);
    }
    SetWindowPos(handle, nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER |
                     SWP_NOACTIVATE);
    emit stateChanged();
}

void AppWindowWin::setFrame(const QRect& frame) {
    SetWindowPos(asWindowHandle(id_), nullptr, frame.x(), frame.y(), frame.width(),
                 frame.height(), SWP_NOZORDER | SWP_NOACTIVATE);
}

void AppWindowWin::startMove() {
    if (window_) {
        static_cast<void>(window_->startSystemMove());
    }
}

void AppWindowWin::startResize(int edges) {
    if (window_) {
        static_cast<void>(window_->startSystemResize(Qt::Edges::fromInt(edges)));
    }
}

void AppWindowWin::showSystemMenu() {
    const HWND window = asWindowHandle(id_);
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

void AppWindowWin::minimize() {
    if (!window_) {
        return;
    }
    // Through Qt it would first leave the fullscreen Qt read from the
    // window's size, with no saved frame to return to.
    if (fullscreen_) {
        ShowWindow(asWindowHandle(id_), SW_MINIMIZE);
        return;
    }
    window_->showMinimized();
}

void AppWindowWin::toggleMaximized() {
    setMaximized(!maximized());
}

void AppWindowWin::toggleFullscreen() {
    setFullscreen(!fullscreen());
}

void AppWindowWin::requestClose() {
    emit closeRequested();
}

bool AppWindowWin::nativeEventFilter(const QByteArray& /*eventType*/, void* message,
                                     qintptr* result) {
    // On Windows Qt always passes a MSG here.
    const MSG& native = *static_cast<const MSG*>(message);
    if (id_ == 0 || native.hwnd != asWindowHandle(id_)) {
        return false;
    }
    switch (native.message) {
    case WM_ENTERSIZEMOVE:
        inSizeMove_ = true;
        return false;
    case WM_EXITSIZEMOVE:
        inSizeMove_ = false;
        // A cancelled drag can discard the last proposed size.
        measureClient();
        return false;
    case WM_NCCALCSIZE:
        return extendClientOverCaption(native, result);
    case WM_SIZE:
        // The client area in physical pixels; Qt handles the message too.
        setPhysicalSize(QSize(LOWORD(native.lParam), HIWORD(native.lParam)));
        return false;
    case WM_CLOSE:
        emit closeRequested();
        // A posted WM_CLOSE reaches the filter from the event loop, which
        // passes no result to fill in.
        if (result != nullptr) {
            *result = 0;
        }
        return true;
    default:
        return false;
    }
}

void AppWindowWin::applyBorderColor() {
    if (id_ == 0) {
        return;  // attach() applies it once the window exists.
    }
    // DWMWA_BORDER_COLOR is Windows 11's; earlier Windows refuse it and keep
    // their own frame, which is fine. An invalid colour hands the choice back.
    const QColor color = borderColor();
    const COLORREF value = color.isValid() ? RGB(color.red(), color.green(), color.blue()) : DWMWA_COLOR_DEFAULT;
    static_cast<void>(DwmSetWindowAttribute(asWindowHandle(id_), DWMWA_BORDER_COLOR, &value, sizeof(value)));
}

bool AppWindowWin::eventFilter(QObject* watched, QEvent* event) {
    // Alt+F4 closes the app through the same path as the close button.
    if (watched == window_ && event->type() == QEvent::Close) {
        event->ignore();
        emit closeRequested();
        return true;
    }
    return AppWindow::eventFilter(watched, event);
}

std::unique_ptr<AppWindow> createAppWindow(const QString& title, const QSize& initialSize) {
    return std::make_unique<AppWindowWin>(title, initialSize);
}

}  // namespace halo::platform
