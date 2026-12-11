#include "window/TextFocusRelease.h"

#include <QEvent>
#include <QEventPoint>
#include <QPointerEvent>
#include <QQuickItem>
#include <QQuickWindow>

namespace halo::app {
namespace {

[[nodiscard]] bool isTextField(const QQuickItem& item) {
    return item.inherits("QQuickTextInput") || item.inherits("QQuickTextEdit");
}

[[nodiscard]] bool isPress(QEvent::Type type) {
    return type == QEvent::MouseButtonPress || type == QEvent::MouseButtonDblClick ||
           type == QEvent::TouchBegin || type == QEvent::TabletPress;
}

}  // namespace

void TextFocusRelease::install(QQuickWindow& window) {
    if (window.findChild<TextFocusRelease*>(Qt::FindDirectChildrenOnly) != nullptr) {
        return;
    }
    // QObject ownership ties the filter to the window.
    static_cast<void>(new TextFocusRelease(window));  // NOLINT(cppcoreguidelines-owning-memory)
}

TextFocusRelease::TextFocusRelease(QQuickWindow& window) : QObject(&window), window_(window) {
    window.installEventFilter(this);
}

QQuickItem* TextFocusRelease::controlOf(QQuickItem& field) {
    QQuickItem* control = &field;
    for (QQuickItem* item = field.parentItem(); item != nullptr; item = item->parentItem()) {
        if (item == field.window()->contentItem()) {
            break;
        }
        control = item;
        if (item->isFocusScope()) {
            break;
        }
    }
    // No scope around the field: the field alone.
    return control->isFocusScope() ? control : &field;
}

bool TextFocusRelease::eventFilter(QObject* watched, QEvent* event) {
    if (watched != &window_ || !isPress(event->type()) || !event->isPointerEvent()) {
        return false;
    }
    QQuickItem* const focused = window_.activeFocusItem();
    if (focused == nullptr || !isTextField(*focused)) {
        return false;
    }
    auto* const pointer = static_cast<QPointerEvent*>(event);
    if (pointer->pointCount() == 0) {
        return false;
    }
    QQuickItem* const control = controlOf(*focused);
    const QPointF scenePoint = pointer->point(0).scenePosition();
    if (control->contains(control->mapFromScene(scenePoint))) {
        return false;
    }
    // Not `forceActiveFocus` on an item above: a focus scope hands active
    // focus straight back down to its focused child, the field. Taking the
    // focus from the control leaves it with the scope around the control.
    control->setFocus(false, Qt::MouseFocusReason);
    return false;
}

}  // namespace halo::app
