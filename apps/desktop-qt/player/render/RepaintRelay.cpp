#include "render/RepaintRelay.h"

#include <QMetaObject>
#include <QQuickItem>

namespace halo::video {

void RepaintRelay::request() {
    const std::scoped_lock lock(mutex_);
    if (item_ == nullptr) {
        return;
    }
    // Queued: mpv's thread must not touch the item, and the item's
    // destructor waits on this lock, so `item_` is alive while it is held.
    QMetaObject::invokeMethod(item_, &QQuickItem::update, Qt::QueuedConnection);
}

void RepaintRelay::detach() {
    const std::scoped_lock lock(mutex_);
    item_ = nullptr;
}

}  // namespace halo::video
