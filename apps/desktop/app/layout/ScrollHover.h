#pragma once

#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

#include <chrono>

namespace halo::app {

/// When a view last scrolled: kept on the view itself (a Flickable), as its
/// child, so it goes with the view and every card inside reads the same one.
/// GUI thread only.
class ScrollActivity final : public QObject {
    Q_OBJECT

public:
    /// The activity of `view`, watching it from now on if nothing was yet.
    static ScrollActivity* of(QQuickItem* view);

    /// Whether the view moved within the last `settle`.
    [[nodiscard]] bool movedWithin(std::chrono::milliseconds settle) const;

public slots:
    void moved();

private:
    explicit ScrollActivity(QQuickItem* view);

    std::chrono::steady_clock::time_point lastMove_{};
};

/// Holds a card's hover back while a view around it is scrolling, as
/// browsers do. Qt Quick hovers what lies under a pointer that has not moved
/// as the page moves under it, so a wheel scroll carries card after card
/// under the pointer and each lights up and settles again in turn, which
/// reads as the rows shaking. The hover arrives once the scroll settles, if
/// the pointer is still on the card.
///
/// The card says when the pointer is on it (`inside`, its `hovered`) and
/// draws its hover from `lit`. Scrolling means a Flickable around the card,
/// sideways or down, moved within the last `kSettle`.
///
/// GUI thread only. Attached objects live and die with their item, and the
/// timer with them, so no callback outlives the card.
class ScrollHover final : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("ScrollHover is an attached property")
    QML_ATTACHED(ScrollHover)
    Q_PROPERTY(bool inside READ inside WRITE setInside NOTIFY insideChanged FINAL)
    Q_PROPERTY(bool lit READ lit NOTIFY litChanged FINAL)

public:
    /// How long after a view's last move it still counts as scrolling: a
    /// scroll moves the view every frame, so this only bridges late frames.
    static constexpr std::chrono::milliseconds kSettle{120};
    /// How often a held hover looks again, so it lands about as the view
    /// comes to rest.
    static constexpr std::chrono::milliseconds kRecheck{50};

    explicit ScrollHover(QObject* parent);
    static ScrollHover* qmlAttachedProperties(QObject* object);

    [[nodiscard]] bool inside() const noexcept { return inside_; }
    void setInside(bool inside);
    [[nodiscard]] bool lit() const noexcept { return lit_; }

signals:
    void insideChanged();
    void litChanged();

private:
    /// Whether any view around the item is scrolling; starts watching the
    /// views not watched yet.
    [[nodiscard]] bool scrollingAround() const;
    void recheck();
    void setLit(bool lit);

    QPointer<QQuickItem> item_;
    QTimer recheck_;
    bool inside_ = false;
    bool lit_ = false;
};

}  // namespace halo::app
