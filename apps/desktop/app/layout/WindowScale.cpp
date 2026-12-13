#include "layout/WindowScale.h"

#include <QEvent>
#include <QQuickWindow>
#include <QScreen>

namespace halo::app {

WindowScale& WindowScale::forWindow(QQuickWindow& window) {
    if (auto* existing = window.findChild<WindowScale*>(Qt::FindDirectChildrenOnly)) {
        return *existing;
    }
    // QObject ownership ties the observer and its event filter to the window.
    return *new WindowScale(window);  // NOLINT(cppcoreguidelines-owning-memory)
}

WindowScale::WindowScale(QQuickWindow& window)
    : QObject(&window), window_(window), ratio_(window.effectiveDevicePixelRatio()) {
    window.installEventFilter(this);
    connect(&window, &QWindow::screenChanged, this, &WindowScale::refresh);
}

bool WindowScale::eventFilter(QObject* watched, QEvent* event) {
    if (watched == &window_ && event->type() == QEvent::DevicePixelRatioChange) {
        refresh();
    }
    return false;
}

void WindowScale::refresh() {
    const qreal ratio = window_.effectiveDevicePixelRatio();
    if (!qFuzzyCompare(ratio_, ratio)) {
        ratio_ = ratio;
        emit ratioChanged(ratio);
    }
}

}  // namespace halo::app
