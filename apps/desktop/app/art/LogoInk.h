#pragma once

#include <QColor>
#include <QImage>

#include <optional>

namespace halo::app {

/// How light a logo is and how much of its box it covers
/// (`core/browse/HeroLogoPolicy`); nothing for what could not be judged.
struct LogoMeasure {
    std::optional<double> luminance;
    std::optional<double> coverage;
};

/// Judges `logo` from a small copy. Thread-safe, as is `readableOnDark`:
/// they touch nothing but their arguments.
[[nodiscard]] LogoMeasure measureLogo(const QImage& logo);

/// `logo` for a dark ground: a black one, which would vanish there, comes back
/// in `ink` with its shape kept; any other comes back as it is.
[[nodiscard]] QImage readableOnDark(const QImage& logo, const QColor& ink);

}  // namespace halo::app
