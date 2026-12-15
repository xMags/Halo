#pragma once

#include <QColor>
#include <QObject>
#include <QRect>
#include <QSize>
#include <QString>
#include <QStringList>

#include <memory>

class QWindow;

namespace halo::platform {

/// The app's one top-level window, seen from the rest of the app: its state
/// (maximized, fullscreen), the moves and resizes the app's own title bar
/// starts, and closing.
///
/// On Windows the window keeps its native frame (shadow, snapping, resize
/// borders) but hands the caption area to the app, which draws its own title
/// bar. Elsewhere the window has no system frame at all (Wayland leaves it to
/// the app, and the frame Qt draws in its place matches nothing): the app
/// draws the title bar, the rounded corners, the outline and the resize
/// borders. The video is an item inside
/// the window's scene (`VideoSurface`), so nothing here knows about it.
///
/// Made before the QML that names it, then given the window QML made
/// (`attach`). GUI thread only.
class AppWindow : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool maximized READ maximized NOTIFY stateChanged)
    Q_PROPERTY(bool fullscreen READ fullscreen WRITE setFullscreen NOTIFY stateChanged)
    /// True where the app draws its own title bar and window buttons; false
    /// where the system's title bar is kept.
    Q_PROPERTY(bool drawsTitleBar READ drawsTitleBar CONSTANT)
    /// True where the app also draws the rest of the frame: rounded corners,
    /// the outline and the resize borders.
    Q_PROPERTY(bool drawsFrame READ drawsFrame CONSTANT)
    /// The window buttons the app draws, in order: `minimize`, `maximize`,
    /// `close`, as the desktop places them (some may be left out).
    Q_PROPERTY(QStringList captionButtons READ captionButtons CONSTANT)
    /// The buttons go at the title bar's start (left) instead of its end.
    Q_PROPERTY(bool captionButtonsLeading READ captionButtonsLeading CONSTANT)
    /// The client area in physical pixels, as the platform has it. Qt keeps a
    /// window's size in whole logical pixels, so at a fractional scale this
    /// can be half a pixel off the logical size times the scale (1798 device
    /// pixels for a 1438 px window at 125%), and the scene is stretched by
    /// that much to fill it; the app's root item undoes the stretch with it.
    Q_PROPERTY(QSize physicalSize READ physicalSize NOTIFY physicalSizeChanged)
    /// The outline the system draws around the window, where it draws one
    /// (Windows 11). Unset, the system picks it, and draws it black while the
    /// window is being resized; the app sets its theme's colour.
    Q_PROPERTY(QColor borderColor READ borderColor WRITE setBorderColor NOTIFY borderColorChanged)

public:
    using QObject::QObject;

    /// Adopts the window: title, minimum and first size, and the frame
    /// handling. It must outlive this object's use of it and be shown only
    /// through `show` or `showOffScreen`.
    virtual void attach(QWindow& window) = 0;

    /// Shows the window and gives it keyboard focus.
    virtual void show() = 0;
    /// Shows the window past the right edge of the desktop without taking
    /// focus from anything, for check runs nobody needs to see. It is never
    /// activated afterwards.
    virtual void showOffScreen() = 0;
    /// Brings a shown window back to the front, restoring it when it is
    /// minimised, as a second launch of the app asks.
    virtual void bringForward() = 0;

    [[nodiscard]] virtual bool maximized() const = 0;
    [[nodiscard]] virtual bool fullscreen() const = 0;
    [[nodiscard]] virtual bool drawsTitleBar() const = 0;
    [[nodiscard]] virtual bool drawsFrame() const { return false; }
    [[nodiscard]] virtual QStringList captionButtons() const {
        return {QStringLiteral("minimize"), QStringLiteral("maximize"), QStringLiteral("close")};
    }
    [[nodiscard]] virtual bool captionButtonsLeading() const { return false; }
    [[nodiscard]] QSize physicalSize() const { return physicalSize_; }
    [[nodiscard]] QColor borderColor() const { return borderColor_; }
    void setBorderColor(const QColor& color) {
        if (color == borderColor_) {
            return;
        }
        borderColor_ = color;
        applyBorderColor();
        emit borderColorChanged();
    }
    virtual void setMaximized(bool maximized) = 0;
    virtual void setFullscreen(bool fullscreen) = 0;

    /// Places the window's outer frame, in the platform's window coordinates
    /// (physical pixels on Windows). For the self-test.
    virtual void setFrame(const QRect& frame) = 0;

    /// Starts a system move or resize from a press in the app's title bar or
    /// edges. `edges` is a combination of `Qt::Edge` values.
    Q_INVOKABLE virtual void startMove() = 0;
    Q_INVOKABLE virtual void startResize(int edges) = 0;
    /// Opens the system menu (Restore, Move, Size, Minimize, Close) at the
    /// pointer, for a right click on the app's own title bar. Nothing where
    /// the system draws the title bar itself.
    Q_INVOKABLE virtual void showSystemMenu() {}
    Q_INVOKABLE virtual void minimize() = 0;
    Q_INVOKABLE virtual void toggleMaximized() = 0;
    Q_INVOKABLE virtual void toggleFullscreen() = 0;
    /// Asks to close the app, as the window's close button does.
    Q_INVOKABLE virtual void requestClose() = 0;

signals:
    void stateChanged();
    void physicalSizeChanged();
    void borderColorChanged();
    /// The user asked to close the app (close button, Alt+F4, the taskbar).
    void closeRequested();

protected:
    /// Hands `borderColor` to the system; nothing where it draws no outline.
    virtual void applyBorderColor() {}

    /// For the platform's implementation, whenever the client area changes.
    void setPhysicalSize(QSize size) {
        if (size == physicalSize_) {
            return;
        }
        physicalSize_ = size;
        emit physicalSizeChanged();
    }

private:
    QSize physicalSize_;
    QColor borderColor_;
};

/// The window for the current platform. Nothing is shown before `attach`.
[[nodiscard]] std::unique_ptr<AppWindow> createAppWindow(const QString& title,
                                                         const QSize& initialSize);

}  // namespace halo::platform
