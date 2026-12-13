#pragma once

#include <QString>

namespace halo::app {

/// The font families the interface is set in.
struct FontFamilies {
    /// Body text.
    QString sans;
    /// Large titles.
    QString display;
    /// Numbers, kickers and badges.
    QString mono;
    /// The system icon font (Segoe Fluent Icons, or Segoe MDL2 Assets on
    /// Windows 10), empty where there is none: icons then come from the
    /// bundled SVG set. The font is the system's and is never bundled.
    QString icons;
};

/// Picks the families for this system and registers the bundled faces.
/// Windows 11 uses its own Segoe UI Variable, as the system shell does; other
/// systems get the bundled Inter. JetBrains Mono is bundled everywhere so
/// metadata renders identically offline. Needs the GUI application object.
[[nodiscard]] FontFamilies loadFontFamilies();

}  // namespace halo::app
