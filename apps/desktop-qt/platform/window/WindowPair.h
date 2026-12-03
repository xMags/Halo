#pragma once

#include <QObject>
#include <QRect>
#include <QSize>
#include <QString>

#include <memory>

class QWindow;

namespace halo::platform {

/// The app's two top-level windows, kept behaving as one.
///
/// The host window is a plain native window that mpv paints completely. The
/// interface window is a frameless, transparent Qt Quick window that always
/// covers the host's client area exactly and holds the whole user interface.
/// HDR passthrough needs mpv to own a real window, so the video cannot be an
/// item inside the Qt Quick scene.
///
/// This is the only type that knows there are two windows. Everything else
/// asks it to move, resize, maximize or go fullscreen and treats the result
/// as a single window. GUI thread only.
class WindowPair : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool maximized READ maximized NOTIFY stateChanged)
    Q_PROPERTY(bool fullscreen READ fullscreen WRITE setFullscreen NOTIFY stateChanged)
    /// True where the app draws its own title bar and window buttons; false
    /// where the system's title bar is kept.
    Q_PROPERTY(bool drawsTitleBar READ drawsTitleBar CONSTANT)

public:
    using QObject::QObject;

    /// The native handle mpv embeds into. Valid from construction on.
    [[nodiscard]] virtual quintptr hostWindowId() const = 0;

    /// Adopts the interface window. It must outlive neither the pair nor be
    /// shown by anyone else: the pair shows, hides and places it.
    virtual void attachInterface(QWindow& interfaceWindow) = 0;

    /// Shows both windows and gives the interface window keyboard focus.
    virtual void show() = 0;
    /// Shows both windows past the right edge of the desktop without taking
    /// focus from anything, for check runs nobody needs to see. The pair is
    /// never activated afterwards.
    virtual void showOffScreen() = 0;

    [[nodiscard]] virtual bool maximized() const = 0;
    [[nodiscard]] virtual bool fullscreen() const = 0;
    [[nodiscard]] virtual bool drawsTitleBar() const = 0;

    virtual void setMaximized(bool maximized) = 0;
    virtual void setFullscreen(bool fullscreen) = 0;

    /// Places the host's outer frame, in the platform's window coordinates.
    virtual void setHostFrame(const QRect& frame) = 0;

    /// The area mpv paints, in physical pixels.
    [[nodiscard]] virtual QSize videoAreaPixelSize() const = 0;

    /// Whether the interface window covers the host's client area exactly
    /// right now. For diagnostics.
    [[nodiscard]] virtual bool surfacesAligned() const = 0;

    /// Starts a system move or resize of the pair from a press in the
    /// interface window. `edges` is a combination of `Qt::Edge` values.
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
    /// The area mpv paints moved or changed size.
    void videoAreaChanged();
    /// The user asked to close the app from either window.
    void closeRequested();
};

/// Builds the pair for the current platform, with the host window created
/// (so `hostWindowId` is valid) but not yet shown.
[[nodiscard]] std::unique_ptr<WindowPair> createWindowPair(const QString& title,
                                                           const QSize& initialSize);

}  // namespace halo::platform
