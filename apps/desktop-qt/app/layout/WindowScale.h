#pragma once

#include <QObject>

class QEvent;
class QQuickWindow;

namespace halo::app {

/// One GUI-thread observer shared by all items in the window.
class WindowScale final : public QObject {
    Q_OBJECT

public:
    [[nodiscard]] static WindowScale& forWindow(QQuickWindow& window);
    [[nodiscard]] qreal ratio() const noexcept { return ratio_; }

signals:
    void ratioChanged(qreal ratio);

private:
    explicit WindowScale(QQuickWindow& window);
    bool eventFilter(QObject* watched, QEvent* event) override;
    void refresh();

    QQuickWindow& window_;
    qreal ratio_;
};

}  // namespace halo::app
