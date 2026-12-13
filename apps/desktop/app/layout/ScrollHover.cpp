#include "layout/ScrollHover.h"

namespace halo::app {

namespace {

/// Qt Quick's Flickable (and the views built on it), named by class since
/// its type is private to Qt.
bool isView(const QQuickItem* item) { return item->inherits("QQuickFlickable"); }

}  // namespace

ScrollActivity::ScrollActivity(QQuickItem* view) : QObject(view) {
    // Connected by name: the view's type is private to Qt.
    connect(view, SIGNAL(contentXChanged()), this, SLOT(moved()));
    connect(view, SIGNAL(contentYChanged()), this, SLOT(moved()));
}

ScrollActivity* ScrollActivity::of(QQuickItem* view) {
    if (auto* const existing = view->findChild<ScrollActivity*>(QString(), Qt::FindDirectChildrenOnly);
        existing != nullptr) {
        return existing;
    }
    // Owned by the view, as its child.
    return new ScrollActivity(view);  // NOLINT(cppcoreguidelines-owning-memory)
}

bool ScrollActivity::movedWithin(std::chrono::milliseconds settle) const {
    return std::chrono::steady_clock::now() - lastMove_ < settle;
}

void ScrollActivity::moved() { lastMove_ = std::chrono::steady_clock::now(); }

ScrollHover::ScrollHover(QObject* parent)
    : QObject(parent), item_(qobject_cast<QQuickItem*>(parent)) {
    recheck_.setInterval(kRecheck);
    connect(&recheck_, &QTimer::timeout, this, &ScrollHover::recheck);
    if (item_ != nullptr) {
        // Watched as the card arrives in the scene, so the first scroll that
        // carries it under the pointer is already seen.
        connect(item_, &QQuickItem::windowChanged, this,
                [this] { static_cast<void>(scrollingAround()); });
    }
}

ScrollHover* ScrollHover::qmlAttachedProperties(QObject* object) {
    // Owned by the item it is attached to.
    return new ScrollHover(object);  // NOLINT(cppcoreguidelines-owning-memory)
}

void ScrollHover::setInside(bool inside) {
    if (inside_ == inside) {
        return;
    }
    inside_ = inside;
    emit insideChanged();
    if (!inside_) {
        recheck_.stop();
        setLit(false);
        return;
    }
    if (scrollingAround()) {
        recheck_.start();
        return;
    }
    setLit(true);
}

bool ScrollHover::scrollingAround() const {
    if (item_ == nullptr) {
        return false;
    }
    // Every view counts: a shelf scrolls sideways inside a page that scrolls
    // down, and either one moving carries the card.
    bool scrolling = false;
    for (QQuickItem* item = item_->parentItem(); item != nullptr; item = item->parentItem()) {
        if (isView(item) && ScrollActivity::of(item)->movedWithin(kSettle)) {
            scrolling = true;
        }
    }
    return scrolling;
}

void ScrollHover::recheck() {
    if (!inside_) {
        recheck_.stop();
        return;
    }
    if (scrollingAround()) {
        return;
    }
    recheck_.stop();
    setLit(true);
}

void ScrollHover::setLit(bool lit) {
    if (lit_ == lit) {
        return;
    }
    lit_ = lit;
    emit litChanged();
}

}  // namespace halo::app
