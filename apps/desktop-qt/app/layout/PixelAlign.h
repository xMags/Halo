#pragma once

#include "layout/PixelSnap.h"

#include <QList>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QtQml/qqmlregistration.h>

class QMatrix4x4;
class QQuickWindow;

namespace halo::app {

/// Returning a value from a notified QML property makes calls to pixels()
/// re-evaluate when the scale changes, including bindings to border widths.
class PixelGrid {
    Q_GADGET
    QML_VALUE_TYPE(pixelGrid)
    Q_PROPERTY(qreal ratio READ ratio CONSTANT FINAL)

public:
    PixelGrid() = default;
    explicit PixelGrid(qreal ratio) : ratio_(ratio) {}
    [[nodiscard]] qreal ratio() const noexcept { return ratio_; }
    Q_INVOKABLE [[nodiscard]] qreal pixels(qreal logical) const {
        return wholeDevicePixels(logical, ratio_);
    }

private:
    qreal ratio_ = 1.0;
};

/// The transform `PixelAlign` adds to its item: a shift under a device pixel
/// and a stretch under one, about the item's origin.
class PixelSnapTransform final : public QQuickTransform {
    Q_OBJECT

public:
    using QQuickTransform::QQuickTransform;

    void setSnap(const PixelSnap& snap);
    void applyTo(QMatrix4x4* matrix) const override;

private:
    PixelSnap snap_;
};

/// Layout rounding for Qt Quick, as Windows does for its own controls: an
/// item with `PixelAlign.enabled` is drawn with its edges (or, with
/// `baseline`, its text baseline) on whole device pixels of its window. At a
/// fractional scale such as 125% a one-pixel border or stroke otherwise
/// starts between pixels and lights two of them half way, which reads as a
/// smudge on every line.
///
/// The item's layout is untouched: it is drawn shifted and stretched by less
/// than a device pixel. The snap follows the item's size and the position of
/// it and every item above it, so it holds as pages scroll and the window
/// resizes; transforms above it (a scale animation) are not accounted for.
/// `hairline` is one device pixel in logical units, for borders and
/// dividers, and `grid.pixels(n)` rounds a width to whole device pixels.
///
/// GUI thread only. Attached objects live and die with their item.
class PixelAlign final : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("PixelAlign is an attached property")
    QML_ATTACHED(PixelAlign)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged FINAL)
    Q_PROPERTY(bool baseline READ baseline WRITE setBaseline NOTIFY baselineChanged FINAL)
    Q_PROPERTY(qreal hairline READ hairline NOTIFY ratioChanged FINAL)
    Q_PROPERTY(halo::app::PixelGrid grid READ grid NOTIFY ratioChanged FINAL)

public:
    explicit PixelAlign(QObject* parent);
    static PixelAlign* qmlAttachedProperties(QObject* object);

    [[nodiscard]] bool enabled() const noexcept { return enabled_; }
    void setEnabled(bool enabled);
    [[nodiscard]] bool baseline() const noexcept { return baseline_; }
    void setBaseline(bool baseline);
    [[nodiscard]] qreal hairline() const noexcept { return 1.0 / ratio_; }

    [[nodiscard]] PixelGrid grid() const noexcept { return PixelGrid(ratio_); }

signals:
    void enabledChanged();
    void baselineChanged();
    void ratioChanged();

private:
    void follow();
    void place();
    void followWindow(QQuickWindow* window);
    void setRatio(qreal ratio);

    QPointer<QQuickItem> item_;
    PixelSnapTransform* transform_ = nullptr;
    QList<QMetaObject::Connection> links_;
    QMetaObject::Connection scaleLink_;
    qreal ratio_ = 1.0;
    bool enabled_ = false;
    bool baseline_ = false;
};

}  // namespace halo::app
