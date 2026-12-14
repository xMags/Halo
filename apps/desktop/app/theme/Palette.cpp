#include "theme/Palette.h"

#include <array>
#include <cmath>

namespace halo::app {

namespace {

QColor rgb(int red, int green, int blue) {
    return {red, green, blue};
}

/// A CSS `rgba()` colour: channels 0 to 255, alpha 0 to 1.
QColor rgba(int red, int green, int blue, double alpha) {
    return {red, green, blue, static_cast<int>(std::lround(alpha * 255.0))};
}

constexpr std::array kTokens = {
    PaletteToken{"m", "window"},
    PaletteToken{"ly", "contentLayer"},
    PaletteToken{"nvl", "navContentLayer"},
    PaletteToken{"nvs", "navContentStroke"},
    PaletteToken{"cd", "cardFill"},
    PaletteToken{"cs", "cardStroke"},
    PaletteToken{"ct", "controlFill"},
    PaletteToken{"cts", "controlStroke"},
    PaletteToken{"cth", "controlHover"},
    PaletteToken{"sb", "subtleHover"},
    PaletteToken{"sbp", "subtlePressed"},
    PaletteToken{"phs-a", "softPlaceholderStart"},
    PaletteToken{"phs-b", "softPlaceholderEnd"},
    PaletteToken{"phs-glyph", "softPlaceholderGlyph"},
    PaletteToken{"t1", "textPrimary"},
    PaletteToken{"t2", "textSecondary"},
    PaletteToken{"t3", "textTertiary"},
    PaletteToken{"t4", "textQuaternary"},
    PaletteToken{"ac", "accent"},
    PaletteToken{"aa", "accentFill"},
    PaletteToken{"oa", "onAccent"},
    PaletteToken{"at", "accentTint"},
    PaletteToken{"su", "success"},
    PaletteToken{"sut", "successTint"},
    PaletteToken{"sus", "successStroke"},
    PaletteToken{"ca", "caution"},
    PaletteToken{"cat", "cautionTint"},
    PaletteToken{"cas", "cautionStroke"},
    PaletteToken{"cr", "critical"},
    PaletteToken{"crt", "criticalTint"},
    PaletteToken{"crs", "criticalStroke"},
    PaletteToken{"df", "dangerFill"},
    PaletteToken{"dh", "dangerHover"},
    PaletteToken{"tt", "tile"},
    PaletteToken{"tb", "tileSecondary"},
    PaletteToken{"dv", "divider"},
    PaletteToken{"ns", "navSelection"},
    PaletteToken{"p1", "placeholderArtStart"},
    PaletteToken{"p2", "placeholderArtEnd"},
    PaletteToken{"chd", "chartDim"},
    PaletteToken{"pt", "placeholderCaption"},
    PaletteToken{"hs1", "heroScrimStrong"},
    PaletteToken{"hs2", "heroScrimSoft"},
    PaletteToken{"ds", "sheetSurface"},
    PaletteToken{"fl", "flyoutSurface"},
    PaletteToken{"crb", "criticalBackground"},
    PaletteToken{"ib", "infoFill"},
    PaletteToken{"is", "infoStroke"},
    PaletteToken{"bmf", "mutedFill"},
    PaletteToken{"cst", "controlStrongStroke"},
    PaletteToken{"ces", "controlElevationStroke"},
    PaletteToken{"chs", "cardHoverStroke"},
    PaletteToken{"chsh", "cardHoverShadow"},
    PaletteToken{"tfa", "textFieldActiveFill"},
    PaletteToken{"tps", "placeholderText"},
    PaletteToken{"tpt", "placeholderTextFocused"},
    PaletteToken{"ctd", "controlFillDisabled"},
    PaletteToken{"caf2", "controlAltFillSecondary"},
    PaletteToken{"caf3", "controlAltFillTertiary"},
    PaletteToken{"caf4", "controlAltFillQuaternary"},
    PaletteToken{"csd", "controlStrongStrokeDisabled"},
    PaletteToken{"aad", "accentFillDisabled"},
    PaletteToken{"oad", "onAccentDisabled"},
    PaletteToken{"csf", "controlSolidFill"},
    PaletteToken{"bdf", "badgeFill"},
    PaletteToken{"bdp", "badgePlate"},
    PaletteToken{"bdt", "badgeTierText"},
    PaletteToken{"bdi", "badgeDetailText"},
    PaletteToken{"bds", "badgeStroke"},
    PaletteToken{"glow-a", "glowPrimary"},
    PaletteToken{"glow-b", "glowSecondary"},
};

}  // namespace

Palette::Palette(ColorScheme scheme, QObject* parent) : QObject(parent) {
    if (scheme == ColorScheme::Dark) {
        window_ = rgb(0x0a, 0x0c, 0x11);
        windowBorder_ = rgb(0x2a, 0x2e, 0x3a);
        contentLayer_ = rgba(28, 32, 42, 0.35);
        navContentLayer_ = rgba(20, 22, 29, 0.35);
        navContentStroke_ = rgba(0, 0, 0, 0.2);
        cardFill_ = rgba(30, 34, 46, 0.55);
        cardStroke_ = rgba(60, 68, 86, 0.55);
        controlFill_ = rgba(40, 46, 60, 0.6);
        controlStroke_ = rgba(60, 68, 86, 0.5);
        controlHover_ = rgba(52, 60, 78, 0.6);
        subtleHover_ = rgba(40, 46, 60, 0.5);
        subtlePressed_ = rgba(40, 46, 60, 0.35);
        softPlaceholderStart_ = rgb(0x23, 0x26, 0x3a);
        softPlaceholderEnd_ = rgb(0x1a, 0x1c, 0x2b);
        softPlaceholderGlyph_ = rgba(255, 255, 255, 0.18);
        textPrimary_ = rgb(0xf4, 0xf6, 0xfb);
        textSecondary_ = rgb(0xc7, 0xcd, 0xd9);
        textTertiary_ = rgb(0x8b, 0x93, 0xa5);
        textQuaternary_ = rgb(0x6f, 0x77, 0x89);
        accent_ = rgb(0x4c, 0xc2, 0xff);
        accentFill_ = rgb(0x4c, 0xc2, 0xff);
        onAccent_ = rgb(0x00, 0x00, 0x00);
        accentTint_ = rgba(10, 132, 255, 0.16);
        success_ = rgb(0x5d, 0xd3, 0x9e);
        successTint_ = rgba(93, 211, 158, 0.12);
        successStroke_ = rgba(93, 211, 158, 0.28);
        caution_ = rgb(0xff, 0xd4, 0x79);
        cautionTint_ = rgba(255, 212, 121, 0.12);
        cautionStroke_ = rgba(255, 212, 121, 0.24);
        critical_ = rgb(0xff, 0x6b, 0x6b);
        criticalTint_ = rgba(255, 107, 107, 0.08);
        criticalStroke_ = rgba(255, 107, 107, 0.34);
        dangerFill_ = rgb(0xc4, 0x2b, 0x1c);
        dangerHover_ = rgb(0xd1, 0x3a, 0x2a);
        tile_ = rgba(255, 255, 255, 0.043);
        tileSecondary_ = rgba(255, 255, 255, 0.024);
        divider_ = rgba(60, 68, 86, 0.55);
        navSelection_ = rgba(10, 132, 255, 0.2);
        placeholderArtStart_ = rgb(0x1c, 0x20, 0x2a);
        placeholderArtEnd_ = rgb(0x14, 0x16, 0x1d);
        chartDim_ = rgba(10, 132, 255, 0.32);
        placeholderCaption_ = rgba(255, 255, 255, 0.341);
        heroScrimStrong_ = rgba(10, 12, 17, 0.961);
        heroScrimSoft_ = rgba(10, 12, 17, 0.62);
        sheetSurface_ = rgba(20, 22, 29, 0.98);
        flyoutSurface_ = rgb(0x1c, 0x20, 0x2a);
        criticalBackground_ = rgb(0x2a, 0x16, 0x1a);
        infoFill_ = rgba(10, 132, 255, 0.1);
        infoStroke_ = rgba(10, 132, 255, 0.32);
        mutedFill_ = rgba(255, 255, 255, 0.122);
        controlStrongStroke_ = rgba(255, 255, 255, 0.545);
        controlElevationStroke_ = rgba(255, 255, 255, 0.094);
        cardHoverStroke_ = rgba(255, 255, 255, 0.3);
        cardHoverShadow_ = rgba(0, 0, 0, 0.6);
        textFieldActiveFill_ = rgba(10, 12, 17, 0.75);
        placeholderText_ = rgba(255, 255, 255, 0.773);
        placeholderTextFocused_ = rgba(255, 255, 255, 0.529);
        controlFillDisabled_ = rgba(255, 255, 255, 0.043);
        controlAltFillSecondary_ = rgba(0, 0, 0, 0.098);
        controlAltFillTertiary_ = rgba(255, 255, 255, 0.043);
        controlAltFillQuaternary_ = rgba(255, 255, 255, 0.071);
        controlStrongStrokeDisabled_ = rgba(255, 255, 255, 0.157);
        accentFillDisabled_ = rgba(255, 255, 255, 0.157);
        onAccentDisabled_ = rgba(255, 255, 255, 0.529);
        controlSolidFill_ = rgb(0x2a, 0x30, 0x40);
        badgeFill_ = rgba(255, 255, 255, 0.122);
        badgePlate_ = rgb(0x14, 0x16, 0x1d);
        badgeTierText_ = rgba(255, 255, 255, 0.784);
        badgeDetailText_ = rgba(255, 255, 255, 0.608);
        badgeStroke_ = rgba(255, 255, 255, 0.149);
        glowPrimary_ = rgba(10, 132, 255, 0.12);
        glowSecondary_ = rgba(168, 120, 255, 0.102);
        placeholderStripe_ = QUrl(QStringLiteral("qrc:/qt/qml/Halo/Ui/assets/stripe-dark.png"));
        return;
    }
    window_ = rgb(0xf4, 0xf6, 0xfa);
    windowBorder_ = rgb(0xc6, 0xca, 0xd3);
    contentLayer_ = rgba(255, 255, 255, 0.7);
    navContentLayer_ = rgba(255, 255, 255, 0.55);
    navContentStroke_ = rgba(16, 24, 40, 0.06);
    cardFill_ = rgba(255, 255, 255, 0.82);
    cardStroke_ = rgba(16, 24, 40, 0.08);
    controlFill_ = rgba(255, 255, 255, 0.85);
    controlStroke_ = rgba(16, 24, 40, 0.09);
    controlHover_ = rgba(16, 24, 40, 0.045);
    subtleHover_ = rgba(16, 24, 40, 0.035);
    subtlePressed_ = rgba(16, 24, 40, 0.022);
    softPlaceholderStart_ = rgb(0xe6, 0xe9, 0xf1);
    softPlaceholderEnd_ = rgb(0xda, 0xde, 0xe8);
    softPlaceholderGlyph_ = rgba(16, 24, 40, 0.22);
    textPrimary_ = rgb(0x0e, 0x12, 0x20);
    textSecondary_ = rgb(0x3b, 0x43, 0x54);
    textTertiary_ = rgb(0x5d, 0x65, 0x77);
    textQuaternary_ = rgb(0x8a, 0x92, 0xa3);
    accent_ = rgb(0x00, 0x70, 0xe0);
    accentFill_ = rgb(0x00, 0x70, 0xe0);
    onAccent_ = rgb(0xff, 0xff, 0xff);
    accentTint_ = rgba(0, 112, 224, 0.1);
    success_ = rgb(0x13, 0x87, 0x5a);
    successTint_ = rgba(19, 135, 90, 0.1);
    successStroke_ = rgba(19, 135, 90, 0.28);
    caution_ = rgb(0xa4, 0x5f, 0x00);
    cautionTint_ = rgba(164, 95, 0, 0.12);
    cautionStroke_ = rgba(164, 95, 0, 0.24);
    critical_ = rgb(0xd1, 0x34, 0x3b);
    criticalTint_ = rgba(209, 52, 59, 0.08);
    criticalStroke_ = rgba(209, 52, 59, 0.34);
    dangerFill_ = rgb(0xc4, 0x2b, 0x1c);
    dangerHover_ = rgb(0xd1, 0x3a, 0x2a);
    tile_ = rgba(16, 24, 40, 0.035);
    tileSecondary_ = rgba(16, 24, 40, 0.02);
    divider_ = rgba(16, 24, 40, 0.08);
    navSelection_ = rgba(0, 112, 224, 0.1);
    placeholderArtStart_ = rgb(0xe6, 0xe9, 0xf0);
    placeholderArtEnd_ = rgb(0xef, 0xf1, 0xf6);
    chartDim_ = rgba(0, 112, 224, 0.24);
    placeholderCaption_ = rgba(16, 24, 40, 0.38);
    heroScrimStrong_ = rgba(244, 246, 250, 0.96);
    heroScrimSoft_ = rgba(244, 246, 250, 0.5);
    sheetSurface_ = rgba(244, 246, 250, 0.985);
    flyoutSurface_ = rgb(0xfa, 0xfb, 0xfd);
    criticalBackground_ = rgb(0xfd, 0xea, 0xea);
    infoFill_ = rgba(0, 112, 224, 0.06);
    infoStroke_ = rgba(0, 112, 224, 0.22);
    mutedFill_ = rgba(16, 24, 40, 0.07);
    controlStrongStroke_ = rgba(16, 24, 40, 0.42);
    controlElevationStroke_ = rgba(16, 24, 40, 0.14);
    cardHoverStroke_ = rgba(16, 24, 40, 0.2);
    cardHoverShadow_ = rgba(16, 24, 40, 0.25);
    textFieldActiveFill_ = rgb(0xff, 0xff, 0xff);
    placeholderText_ = rgba(16, 24, 40, 0.6);
    placeholderTextFocused_ = rgba(16, 24, 40, 0.44);
    controlFillDisabled_ = rgba(249, 249, 249, 0.302);
    controlAltFillSecondary_ = rgba(0, 0, 0, 0.024);
    controlAltFillTertiary_ = rgba(0, 0, 0, 0.059);
    controlAltFillQuaternary_ = rgba(0, 0, 0, 0.094);
    controlStrongStrokeDisabled_ = rgba(0, 0, 0, 0.216);
    accentFillDisabled_ = rgba(0, 0, 0, 0.216);
    onAccentDisabled_ = rgb(0xff, 0xff, 0xff);
    controlSolidFill_ = rgb(0xff, 0xff, 0xff);
    badgeFill_ = rgba(0, 0, 0, 0.078);
    badgePlate_ = rgb(0x4a, 0x4a, 0x52);
    badgeTierText_ = rgb(0xf4, 0xf4, 0xf6);
    badgeDetailText_ = rgba(0, 0, 0, 0.659);
    badgeStroke_ = rgba(0, 0, 0, 0.122);
    glowPrimary_ = rgba(0, 112, 224, 0.07);
    glowSecondary_ = rgba(120, 80, 200, 0.05);
    placeholderStripe_ = QUrl(QStringLiteral("qrc:/qt/qml/Halo/Ui/assets/stripe-light.png"));
}

std::span<const PaletteToken> Palette::tokens() noexcept {
    return kTokens;
}

}  // namespace halo::app
