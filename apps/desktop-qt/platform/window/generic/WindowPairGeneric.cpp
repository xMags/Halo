#include "window/generic/WindowPairGeneric.h"

#include <QEvent>
#include <QVariant>
#include <QRect>
#include <QScreen>

namespace halo::platform {

namespace {

constexpr QSize kMinimumSize{640, 400};

}  // namespace

WindowPairGeneric::WindowPairGeneric(const QString& title, const QSize& initialSize) {
    host_.setTitle(title);
    host_.setMinimumSize(kMinimumSize);
    host_.resize(initialSize);
    host_.create();
    host_.installEventFilter(this);

    connect(&host_, &QWindow::windowStateChanged, this, &WindowPair::stateChanged);
}

quintptr WindowPairGeneric::hostWindowId() const {
    return static_cast<quintptr>(host_.winId());
}

void WindowPairGeneric::attachInterface(QWindow& interfaceWindow) {
    interface_ = &interfaceWindow;
    interfaceWindow.setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    // Transient for the host: window managers keep it above the host and
    // minimize it with the host.
    interfaceWindow.setTransientParent(&host_);
    interfaceWindow.installEventFilter(this);
}

void WindowPairGeneric::show() {
    host_.show();
    if (!interface_) {
        return;
    }
    alignInterface();
    interface_->show();
    interface_->requestActivate();
}

void WindowPairGeneric::showOffScreen() {
    host_.setProperty("_q_showWithoutActivating", QVariant(true));
    const QScreen* const screen = host_.screen();
    if (screen != nullptr) {
        constexpr int kGap = 64;
        const QRect desktop = screen->virtualGeometry();
        host_.setFramePosition({desktop.right() + kGap, desktop.top()});
    }
    host_.show();
    if (!interface_) {
        return;
    }
    interface_->setProperty("_q_showWithoutActivating", QVariant(true));
    alignInterface();
    interface_->show();
}

bool WindowPairGeneric::maximized() const {
    return host_.windowStates().testFlag(Qt::WindowMaximized);
}

bool WindowPairGeneric::fullscreen() const {
    return host_.windowStates().testFlag(Qt::WindowFullScreen);
}

void WindowPairGeneric::setMaximized(bool maximized) {
    host_.setWindowStates(host_.windowStates().setFlag(Qt::WindowMaximized, maximized));
}

void WindowPairGeneric::setFullscreen(bool fullscreen) {
    host_.setWindowStates(host_.windowStates().setFlag(Qt::WindowFullScreen, fullscreen));
}

void WindowPairGeneric::setHostFrame(const QRect& frame) {
    host_.setFramePosition(frame.topLeft());
    host_.resize(frame.size() - (host_.frameGeometry().size() - host_.geometry().size()));
}

QSize WindowPairGeneric::videoAreaPixelSize() const {
    return host_.size() * host_.devicePixelRatio();
}

bool WindowPairGeneric::surfacesAligned() const {
    return interface_ && interface_->geometry() == host_.geometry();
}

void WindowPairGeneric::minimize() {
    host_.showMinimized();
}

void WindowPairGeneric::toggleMaximized() {
    setMaximized(!maximized());
}

void WindowPairGeneric::toggleFullscreen() {
    setFullscreen(!fullscreen());
}

void WindowPairGeneric::requestClose() {
    emit closeRequested();
}

bool WindowPairGeneric::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::Close) {
        // Closing either window closes the app, never one half of the pair.
        event->ignore();
        emit closeRequested();
        return true;
    }
    if (watched == &host_) {
        switch (event->type()) {
        case QEvent::Move:
        case QEvent::Resize:
            alignInterface();
            emit videoAreaChanged();
            break;
        case QEvent::Hide:
            if (interface_) {
                interface_->hide();
            }
            break;
        case QEvent::Show:
            if (interface_) {
                alignInterface();
                interface_->show();
            }
            break;
        default:
            break;
        }
    }
    return WindowPair::eventFilter(watched, event);
}

void WindowPairGeneric::alignInterface() {
    if (interface_) {
        interface_->setGeometry(host_.geometry());
    }
}

std::unique_ptr<WindowPair> createWindowPair(const QString& title, const QSize& initialSize) {
    return std::make_unique<WindowPairGeneric>(title, initialSize);
}

}  // namespace halo::platform
