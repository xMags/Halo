#pragma once

#include <QQuickImageProvider>

namespace halo::app {

/// Draws the app's SVG icons in whatever colour the theme asks for.
///
/// QML asks for `image://halo-icons/<set>/<name>?color=<#aarrggbb>`, where
/// `<set>` is `fluent` (the shared glyphs) or `player` (the player's stroked
/// set). The icon files are single-colour; the colour in the request replaces
/// their ink. The Halo mark has two inks and is drawn here in code:
/// `image://halo-icons/mark?accent=<colour>&ink=<colour>`.
///
/// The size comes from the image's `sourceSize`, so icons stay sharp at any
/// display scale. Stateless; the engine may call it from its loader thread.
class IconImageProvider final : public QQuickImageProvider {
public:
    /// The name to register with `QQmlEngine::addImageProvider`.
    static constexpr auto kProviderId = "halo-icons";

    IconImageProvider();

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;
};

}  // namespace halo::app
