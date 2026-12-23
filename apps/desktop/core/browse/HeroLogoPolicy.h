#pragma once

#include <QByteArray>
#include <QString>

#include <optional>

namespace halo::core {

/// How the title page draws a title's logo, from
/// the retired Tauri client's `src/browse/detail/heroLogoPolicy.ts`. On the light page a
/// light logo would vanish, so it is drawn in the page's ink, or the name is
/// shown instead when the logo is a picture rather than a mark. On the dark
/// page only a black logo would vanish, and takes the ink too.

/// A logo larger than this is not judged (and the name is shown).
inline constexpr qsizetype kHeroLogoMaxBytes = 4 * 1024 * 1024;
/// The logo is judged from a copy this wide.
inline constexpr int kHeroLogoSampleWidth = 96;
/// Above this mean luminance a logo is light.
inline constexpr double kHeroLogoLightMaxLuminance = 0.55;
/// Below this mean luminance a logo is black. Dark reds and black letters with
/// a coloured outline, which read well on a dark page, start at 0.08.
inline constexpr double kHeroLogoBlackMaxLuminance = 0.05;
/// A logo covering more of its box than this is a picture, not a mark.
inline constexpr double kHeroLogoInkMaxCoverage = 0.9;

enum class HeroLogoTreatment { Original, Inked, Name };

/// Only an absolute https address with no spaces is fetched for judging.
[[nodiscard]] bool isHeroLogoUrl(const QString& url);

/// The mean Rec. 709 luma of straight-alpha RGBA bytes, each pixel weighed
/// by its opacity. Nothing when the bytes are not whole pixels or almost
/// nothing is visible.
[[nodiscard]] std::optional<double> heroLogoLuminance(const QByteArray& rgba);

/// The mean opacity of straight-alpha RGBA bytes; nothing when the bytes are
/// not whole pixels.
[[nodiscard]] std::optional<double> heroLogoCoverage(const QByteArray& rgba);

[[nodiscard]] HeroLogoTreatment chooseHeroLogoTreatment(std::optional<double> luminance,
                                                        std::optional<double> coverage,
                                                        bool lightTheme);

}  // namespace halo::core
