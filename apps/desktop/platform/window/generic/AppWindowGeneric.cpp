#include "window/generic/AppWindowGeneric.h"

#include <QEvent>
#include <QRect>
#include <QScreen>
#include <QSurfaceFormat>
#include <QVariant>

namespace halo::platform {

namespace {

constexpr QSize kMinimumSize{640, 400};

}  // namespace

AppWindowGeneric::AppWindowGeneric(const QString& title, const QSize& initialSize)
    : title_(title), initialSize_(initialSize), captionLayout_(readCaptionLayout()) {}

void AppWindowGeneric::attach(QWindow& window) {
    window_ = &window;
    window.setTitle(title_);
    // The app draws the frame. An alpha channel lets its rounded corners show
    // the desktop; set before the window is first shown, which creates it.
    window.setFlag(Qt::FramelessWindowHint);
    QSurfaceFormat format = window.format();
    format.setAlphaBufferSize(8);
    window.setFormat(format);
    window.setMinimumSize(kMinimumSize);
    window.resize(initialSize_);
    window.installEventFilter(this);
    connect(&window, &QWindow::windowStateChanged, this, &AppWindow::stateChanged);
    connect(&window, &QWindow::widthChanged, this, &AppWindowGeneric::measure);
    connect(&window, &QWindow::heightChanged, this, &AppWindowGeneric::measure);
    // A move to a screen with another scale keeps the logical size.
    connect(&window, &QWindow::screenChanged, this, &AppWindowGeneric::measure);
    measure();
}

void AppWindowGeneric::measure() {
    // Without a native size to read: the logical size at the window's scale.
    if (window_) {
        setPhysicalSize((QSizeF(window_->size()) * window_->devicePixelRatio()).toSize());
    }
}

void AppWindowGeneric::show() {
    if (window_) {
        window_->show();
        window_->requestActivate();
    }
}

void AppWindowGeneric::bringForward() {
    if (!window_) {
        return;
    }
    window_->setWindowStates(window_->windowStates() & ~Qt::WindowMinimized);
    window_->show();
    window_->raise();
    window_->requestActivate();
}

void AppWindowGeneric::showOffScreen() {
    if (!window_) {
        return;
    }
    window_->setProperty("_q_showWithoutActivating", QVariant(true));
    if (const QScreen* const screen = window_->screen()) {
        constexpr int kGap = 64;
        const QRect desktop = screen->virtualGeometry();
        window_->setFramePosition({desktop.right() + kGap, desktop.top()});
    }
    window_->show();
}

bool AppWindowGeneric::maximized() const {
    return window_ && window_->windowStates().testFlag(Qt::WindowMaximized);
}

bool AppWindowGeneric::fullscreen() const {
    return window_ && window_->windowStates().testFlag(Qt::WindowFullScreen);
}

void AppWindowGeneric::setMaximized(bool maximized) {
    if (window_) {
        window_->setWindowStates(window_->windowStates().setFlag(Qt::WindowMaximized, maximized));
    }
}

void AppWindowGeneric::setFullscreen(bool fullscreen) {
    if (window_) {
        window_->setWindowStates(
            window_->windowStates().setFlag(Qt::WindowFullScreen, fullscreen));
    }
}

void AppWindowGeneric::setFrame(const QRect& frame) {
    if (!window_) {
        return;
    }
    window_->setFramePosition(frame.topLeft());
    window_->resize(frame.size() - (window_->frameGeometry().size() - window_->geometry().size()));
}

void AppWindowGeneric::startMove() {
    if (window_) {
        static_cast<void>(window_->startSystemMove());
    }
}

void AppWindowGeneric::startResize(int edges) {
    if (window_) {
        static_cast<void>(window_->startSystemResize(Qt::Edges::fromInt(edges)));
    }
}

void AppWindowGeneric::minimize() {
    if (window_) {
        window_->showMinimized();
    }
}

void AppWindowGeneric::toggleMaximized() {
    setMaximized(!maximized());
}

void AppWindowGeneric::toggleFullscreen() {
    setFullscreen(!fullscreen());
}

void AppWindowGeneric::requestClose() {
    emit closeRequested();
}

bool AppWindowGeneric::eventFilter(QObject* watched, QEvent* event) {
    if (watched == window_ && event->type() == QEvent::Close) {
        // Closing the window goes through the app's own close path.
        event->ignore();
        emit closeRequested();
        return true;
    }
    // The scale can change without the screen changing (a scale setting).
    if (watched == window_ && event->type() == QEvent::DevicePixelRatioChange) {
        measure();
    }
    return AppWindow::eventFilter(watched, event);
}

std::unique_ptr<AppWindow> createAppWindow(const QString& title, const QSize& initialSize) {
    return std::make_unique<AppWindowGeneric>(title, initialSize);
}

}  // namespace halo::platform
