#include "layout/PixelAlign.h"

#include <QGuiApplication>
#include <QMatrix4x4>
#include <QQuickWindow>
#include <QScreen>

#include <utility>

namespace halo::app {

void PixelSnapTransform::setSnap(const PixelSnap& snap) {
    if (sameOnScreen(snap, snap_)) {
        return;
    }
    snap_ = snap;
    update();
}

void PixelSnapTransform::applyTo(QMatrix4x4* matrix) const {
    matrix->translate(static_cast<float>(snap_.offset.x()), static_cast<float>(snap_.offset.y()));
    matrix->scale(static_cast<float>(snap_.scale.width()), static_cast<float>(snap_.scale.height()));
}

PixelAlign::PixelAlign(QObject* parent)
    : QObject(parent), item_(qobject_cast<QQuickItem*>(parent)) {
    readRatio();
    if (item_ != nullptr) {
        connect(item_, &QQuickItem::windowChanged, this, [this] {
            readRatio();
            follow();
        });
    }
}

PixelAlign* PixelAlign::qmlAttachedProperties(QObject* object) {
    // Owned by the item it is attached to.
    return new PixelAlign(object);  // NOLINT(cppcoreguidelines-owning-memory)
}

void PixelAlign::setEnabled(bool enabled) {
    if (enabled_ == enabled) {
        return;
    }
    enabled_ = enabled;
    emit enabledChanged();
    follow();
}

void PixelAlign::setBaseline(bool baseline) {
    if (baseline_ == baseline) {
        return;
    }
    baseline_ = baseline;
    emit baselineChanged();
    place();
}

qreal PixelAlign::pixels(qreal logical) const {
    return wholeDevicePixels(logical, ratio_);
}

void PixelAlign::readRatio() {
    qreal ratio = 1.0;
    if (item_ != nullptr && item_->window() != nullptr) {
        ratio = item_->window()->effectiveDevicePixelRatio();
    } else if (const QScreen* screen = QGuiApplication::primaryScreen(); screen != nullptr) {
        ratio = screen->devicePixelRatio();
    }
    if (!(ratio > 0.0)) {
        ratio = 1.0;
    }
    if (qFuzzyCompare(ratio, ratio_)) {
        return;
    }
    ratio_ = ratio;
    emit ratioChanged();
    place();
}

void PixelAlign::follow() {
    for (const QMetaObject::Connection& link : std::as_const(links_)) {
        disconnect(link);
    }
    links_.clear();
    if (!enabled_ || item_ == nullptr) {
        place();
        return;
    }
    if (transform_ == nullptr) {
        transform_ = new PixelSnapTransform(this);  // NOLINT(cppcoreguidelines-owning-memory)
        transform_->appendToItem(item_);
    }
    // The item's own size and baseline, and the place of it and every item
    // above it: any of them moves where its edges fall on the screen.
    links_ << connect(item_, &QQuickItem::widthChanged, this, &PixelAlign::place)
           << connect(item_, &QQuickItem::heightChanged, this, &PixelAlign::place)
           << connect(item_, &QQuickItem::baselineOffsetChanged, this, &PixelAlign::place);
    for (QQuickItem* link = item_; link != nullptr; link = link->parentItem()) {
        links_ << connect(link, &QQuickItem::xChanged, this, &PixelAlign::place)
               << connect(link, &QQuickItem::yChanged, this, &PixelAlign::place)
               << connect(link, &QQuickItem::parentChanged, this, &PixelAlign::follow,
                          Qt::QueuedConnection);
    }
    if (QQuickWindow* window = item_->window(); window != nullptr) {
        links_ << connect(window, &QWindow::screenChanged, this, &PixelAlign::readRatio);
    }
    place();
}

void PixelAlign::place() {
    if (transform_ == nullptr) {
        return;
    }
    if (!enabled_ || item_ == nullptr) {
        transform_->setSnap({});
        return;
    }
    // Where the item's layout puts it, without this transform: through its
    // parent, from its own position.
    const QPointF local(item_->x(), item_->y() + (baseline_ ? item_->baselineOffset() : 0.0));
    QQuickItem* const parent = item_->parentItem();
    const QPointF origin = parent != nullptr ? parent->mapToScene(local) : local;
    transform_->setSnap(snapBox(origin, item_->size(), ratio_, baseline_));
}

}  // namespace halo::app
