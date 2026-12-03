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
};

/// Picks the families for this system and registers the bundled faces.
/// Windows 11 uses its own Segoe UI Variable, as the system shell does; other
/// systems get the bundled Inter. JetBrains Mono is bundled everywhere so
/// metadata renders identically offline. Needs the GUI application object.
[[nodiscard]] FontFamilies loadFontFamilies();

}  // namespace halo::app
