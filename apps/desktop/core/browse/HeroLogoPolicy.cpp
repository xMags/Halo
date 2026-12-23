#include "browse/HeroLogoPolicy.h"

#include <QRegularExpression>

namespace halo::core {

namespace {

/// Below this share of visible pixels a logo is too faint to judge.
constexpr double kMinimumCoverage = 0.002;

bool wholePixels(const QByteArray& rgba) {
    return !rgba.isEmpty() && rgba.size() % 4 == 0;
}

double channel(const QByteArray& rgba, qsizetype index) {
    return static_cast<double>(static_cast<unsigned char>(rgba.at(index)));
}

}  // namespace

bool isHeroLogoUrl(const QString& url) {
    static const QRegularExpression pattern(QStringLiteral("^https://\\S+\\z"),
                                            QRegularExpression::CaseInsensitiveOption);
    return pattern.match(url).hasMatch();
}

std::optional<double> heroLogoLuminance(const QByteArray& rgba) {
    if (!wholePixels(rgba)) {
        return std::nullopt;
    }
    double weighted = 0.0;
    double weight = 0.0;
    for (qsizetype index = 0; index < rgba.size(); index += 4) {
        const double alpha = channel(rgba, index + 3) / 255.0;
        if (alpha <= 0.0) {
            continue;
        }
        // Rec. 709 luma of the pixel's own colour.
        const double luma = (0.2126 * channel(rgba, index) + 0.7152 * channel(rgba, index + 1) +
                             0.0722 * channel(rgba, index + 2)) /
                            255.0;
        weighted += luma * alpha;
        weight += alpha;
    }
    const auto pixelCount = static_cast<double>(rgba.size() / 4);
    if (weight <= 0.0 || weight / pixelCount < kMinimumCoverage) {
        return std::nullopt;
    }
    return weighted / weight;
}

std::optional<double> heroLogoCoverage(const QByteArray& rgba) {
    if (!wholePixels(rgba)) {
        return std::nullopt;
    }
    double opacity = 0.0;
    for (qsizetype index = 3; index < rgba.size(); index += 4) {
        opacity += channel(rgba, index) / 255.0;
    }
    return opacity / static_cast<double>(rgba.size() / 4);
}

HeroLogoTreatment chooseHeroLogoTreatment(std::optional<double> luminance,
                                          std::optional<double> coverage, bool lightTheme) {
    const bool isMark = coverage.has_value() && *coverage <= kHeroLogoInkMaxCoverage;
    if (!lightTheme) {
        const bool isBlack = luminance.has_value() && *luminance < kHeroLogoBlackMaxLuminance;
        return isBlack && isMark ? HeroLogoTreatment::Inked : HeroLogoTreatment::Original;
    }
    if (!luminance.has_value()) {
        return HeroLogoTreatment::Name;
    }
    if (*luminance <= kHeroLogoLightMaxLuminance) {
        return HeroLogoTreatment::Original;
    }
    return isMark ? HeroLogoTreatment::Inked : HeroLogoTreatment::Name;
}

}  // namespace halo::core
