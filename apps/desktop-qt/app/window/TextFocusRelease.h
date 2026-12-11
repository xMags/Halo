#pragma once

#include <QObject>

class QEvent;
class QQuickItem;
class QQuickWindow;

namespace halo::app {

/// Takes the keyboard focus from a text field when the window is pressed
/// outside it, so its cursor stops blinking, as native fields behave. Qt
/// Quick moves focus only to an item that takes it on press: a press on
/// a page's background or a picture leaves the field focused.
///
/// "Outside" means outside the field's own control: the field and its
/// enclosing items up to the first focus scope (a search box, with its clear
/// button). The control gives up its focus, which leaves it with the scope
/// around the control (the page); a field inside a control keeps its place
/// in the control's scope, so focus coming back lands in it. A press on another
/// focusable item still hands the focus to that item afterwards: the press
/// is only observed, never consumed.
///
/// GUI thread only. Owned by its window.
class TextFocusRelease final : public QObject {
    Q_OBJECT

public:
    /// Installs one on `window`; later calls for the same window do nothing.
    static void install(QQuickWindow& window);

    /// The control a press must land in to keep `field` focused.
    [[nodiscard]] static QQuickItem* controlOf(QQuickItem& field);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    explicit TextFocusRelease(QQuickWindow& window);

    QQuickWindow& window_;
};

}  // namespace halo::app
