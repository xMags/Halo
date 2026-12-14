#pragma once

#include <QColor>
#include <QObject>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include <span>

namespace halo::app {

/// The two colour schemes of the app.
enum class ColorScheme { Dark, Light };

/// One colour token: its short name (the custom property of the retired Tauri
/// client's `tokens.css` it came from) and the property here that carries it.
struct PaletteToken {
    const char* cssName;
    const char* property;
};

/// Every colour of one scheme, under a descriptive name: the app's design
/// tokens. Immutable: a theme switch swaps the whole object.
///
/// Generated once from the retired Tauri client's `tokens.css`, then kept by
/// hand; this file is now where they are set.
class Palette final : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(HaloPalette)
    QML_UNCREATABLE("Read it from HaloTheme.palette")

    Q_PROPERTY(QColor window MEMBER window_ CONSTANT FINAL)
    Q_PROPERTY(QColor windowBorder MEMBER windowBorder_ CONSTANT FINAL)
    Q_PROPERTY(QColor contentLayer MEMBER contentLayer_ CONSTANT FINAL)
    Q_PROPERTY(QColor navContentLayer MEMBER navContentLayer_ CONSTANT FINAL)
    Q_PROPERTY(QColor navContentStroke MEMBER navContentStroke_ CONSTANT FINAL)
    Q_PROPERTY(QColor cardFill MEMBER cardFill_ CONSTANT FINAL)
    Q_PROPERTY(QColor cardStroke MEMBER cardStroke_ CONSTANT FINAL)
    Q_PROPERTY(QColor controlFill MEMBER controlFill_ CONSTANT FINAL)
    Q_PROPERTY(QColor controlStroke MEMBER controlStroke_ CONSTANT FINAL)
    Q_PROPERTY(QColor controlHover MEMBER controlHover_ CONSTANT FINAL)
    Q_PROPERTY(QColor subtleHover MEMBER subtleHover_ CONSTANT FINAL)
    Q_PROPERTY(QColor subtlePressed MEMBER subtlePressed_ CONSTANT FINAL)
    Q_PROPERTY(QColor softPlaceholderStart MEMBER softPlaceholderStart_ CONSTANT FINAL)
    Q_PROPERTY(QColor softPlaceholderEnd MEMBER softPlaceholderEnd_ CONSTANT FINAL)
    Q_PROPERTY(QColor softPlaceholderGlyph MEMBER softPlaceholderGlyph_ CONSTANT FINAL)
    Q_PROPERTY(QColor textPrimary MEMBER textPrimary_ CONSTANT FINAL)
    Q_PROPERTY(QColor textSecondary MEMBER textSecondary_ CONSTANT FINAL)
    Q_PROPERTY(QColor textTertiary MEMBER textTertiary_ CONSTANT FINAL)
    Q_PROPERTY(QColor textQuaternary MEMBER textQuaternary_ CONSTANT FINAL)
    Q_PROPERTY(QColor accent MEMBER accent_ CONSTANT FINAL)
    Q_PROPERTY(QColor accentFill MEMBER accentFill_ CONSTANT FINAL)
    Q_PROPERTY(QColor onAccent MEMBER onAccent_ CONSTANT FINAL)
    Q_PROPERTY(QColor accentTint MEMBER accentTint_ CONSTANT FINAL)
    Q_PROPERTY(QColor success MEMBER success_ CONSTANT FINAL)
    Q_PROPERTY(QColor successTint MEMBER successTint_ CONSTANT FINAL)
    Q_PROPERTY(QColor successStroke MEMBER successStroke_ CONSTANT FINAL)
    Q_PROPERTY(QColor caution MEMBER caution_ CONSTANT FINAL)
    Q_PROPERTY(QColor cautionTint MEMBER cautionTint_ CONSTANT FINAL)
    Q_PROPERTY(QColor cautionStroke MEMBER cautionStroke_ CONSTANT FINAL)
    Q_PROPERTY(QColor critical MEMBER critical_ CONSTANT FINAL)
    Q_PROPERTY(QColor criticalTint MEMBER criticalTint_ CONSTANT FINAL)
    Q_PROPERTY(QColor criticalStroke MEMBER criticalStroke_ CONSTANT FINAL)
    Q_PROPERTY(QColor dangerFill MEMBER dangerFill_ CONSTANT FINAL)
    Q_PROPERTY(QColor dangerHover MEMBER dangerHover_ CONSTANT FINAL)
    Q_PROPERTY(QColor tile MEMBER tile_ CONSTANT FINAL)
    Q_PROPERTY(QColor tileSecondary MEMBER tileSecondary_ CONSTANT FINAL)
    Q_PROPERTY(QColor divider MEMBER divider_ CONSTANT FINAL)
    Q_PROPERTY(QColor navSelection MEMBER navSelection_ CONSTANT FINAL)
    Q_PROPERTY(QColor placeholderArtStart MEMBER placeholderArtStart_ CONSTANT FINAL)
    Q_PROPERTY(QColor placeholderArtEnd MEMBER placeholderArtEnd_ CONSTANT FINAL)
    Q_PROPERTY(QColor chartDim MEMBER chartDim_ CONSTANT FINAL)
    Q_PROPERTY(QColor placeholderCaption MEMBER placeholderCaption_ CONSTANT FINAL)
    Q_PROPERTY(QColor heroScrimStrong MEMBER heroScrimStrong_ CONSTANT FINAL)
    Q_PROPERTY(QColor heroScrimSoft MEMBER heroScrimSoft_ CONSTANT FINAL)
    Q_PROPERTY(QColor sheetSurface MEMBER sheetSurface_ CONSTANT FINAL)
    Q_PROPERTY(QColor flyoutSurface MEMBER flyoutSurface_ CONSTANT FINAL)
    Q_PROPERTY(QColor criticalBackground MEMBER criticalBackground_ CONSTANT FINAL)
    Q_PROPERTY(QColor infoFill MEMBER infoFill_ CONSTANT FINAL)
    Q_PROPERTY(QColor infoStroke MEMBER infoStroke_ CONSTANT FINAL)
    Q_PROPERTY(QColor mutedFill MEMBER mutedFill_ CONSTANT FINAL)
    Q_PROPERTY(QColor controlStrongStroke MEMBER controlStrongStroke_ CONSTANT FINAL)
    Q_PROPERTY(QColor controlElevationStroke MEMBER controlElevationStroke_ CONSTANT FINAL)
    Q_PROPERTY(QColor cardHoverStroke MEMBER cardHoverStroke_ CONSTANT FINAL)
    Q_PROPERTY(QColor cardHoverShadow MEMBER cardHoverShadow_ CONSTANT FINAL)
    Q_PROPERTY(QColor textFieldActiveFill MEMBER textFieldActiveFill_ CONSTANT FINAL)
    Q_PROPERTY(QColor placeholderText MEMBER placeholderText_ CONSTANT FINAL)
    Q_PROPERTY(QColor placeholderTextFocused MEMBER placeholderTextFocused_ CONSTANT FINAL)
    Q_PROPERTY(QColor controlFillDisabled MEMBER controlFillDisabled_ CONSTANT FINAL)
    Q_PROPERTY(QColor controlAltFillSecondary MEMBER controlAltFillSecondary_ CONSTANT FINAL)
    Q_PROPERTY(QColor controlAltFillTertiary MEMBER controlAltFillTertiary_ CONSTANT FINAL)
    Q_PROPERTY(QColor controlAltFillQuaternary MEMBER controlAltFillQuaternary_ CONSTANT FINAL)
    Q_PROPERTY(
        QColor controlStrongStrokeDisabled MEMBER controlStrongStrokeDisabled_ CONSTANT FINAL)
    Q_PROPERTY(QColor accentFillDisabled MEMBER accentFillDisabled_ CONSTANT FINAL)
    Q_PROPERTY(QColor onAccentDisabled MEMBER onAccentDisabled_ CONSTANT FINAL)
    Q_PROPERTY(QColor controlSolidFill MEMBER controlSolidFill_ CONSTANT FINAL)
    Q_PROPERTY(QColor badgeFill MEMBER badgeFill_ CONSTANT FINAL)
    Q_PROPERTY(QColor badgePlate MEMBER badgePlate_ CONSTANT FINAL)
    Q_PROPERTY(QColor badgeTierText MEMBER badgeTierText_ CONSTANT FINAL)
    Q_PROPERTY(QColor badgeDetailText MEMBER badgeDetailText_ CONSTANT FINAL)
    Q_PROPERTY(QColor badgeStroke MEMBER badgeStroke_ CONSTANT FINAL)
    Q_PROPERTY(QColor glowPrimary MEMBER glowPrimary_ CONSTANT FINAL)
    Q_PROPERTY(QColor glowSecondary MEMBER glowSecondary_ CONSTANT FINAL)
    /// The striped image behind every empty art slot (`--ps`).
    Q_PROPERTY(QUrl placeholderStripe MEMBER placeholderStripe_ CONSTANT FINAL)

public:
    explicit Palette(ColorScheme scheme, QObject* parent = nullptr);

    /// Every colour token with the property that carries it, for the test
    /// that checks each holds a colour.
    [[nodiscard]] static std::span<const PaletteToken> tokens() noexcept;

private:
    QColor window_;                    // `--m`. The window ground.
    QColor windowBorder_;              // The system-drawn outline around the window. Opaque.
    QColor contentLayer_;              // `--ly`. The content layer over the ground.
    QColor navContentLayer_;           // `--nvl`. Fill under the content host, beside the nav rail.
    QColor navContentStroke_;          // `--nvs`. Stroke of the content host.
    QColor cardFill_;                  // `--cd`
    QColor cardStroke_;                // `--cs`
    QColor controlFill_;               // `--ct`
    QColor controlStroke_;             // `--cts`
    QColor controlHover_;              // `--cth`
    QColor subtleHover_;               // `--sb`
    QColor subtlePressed_;             // `--sbp`
    QColor softPlaceholderStart_;      // `--phs-a`. Soft placeholder gradient, first stop.
    QColor softPlaceholderEnd_;        // `--phs-b`. Soft placeholder gradient, last stop.
    QColor softPlaceholderGlyph_;      // `--phs-glyph`. The faint glyph on a soft placeholder.
    QColor textPrimary_;               // `--t1`
    QColor textSecondary_;             // `--t2`
    QColor textTertiary_;              // `--t3`
    QColor textQuaternary_;            // `--t4`
    QColor accent_;                    // `--ac`. Accent that is safe as text.
    QColor accentFill_;                // `--aa`. Accent as a button fill.
    QColor onAccent_;                  // `--oa`. Label colour on an accent fill.
    QColor accentTint_;                // `--at`
    QColor success_;                   // `--su`
    QColor successTint_;               // `--sut`
    QColor successStroke_;             // `--sus`
    QColor caution_;                   // `--ca`
    QColor cautionTint_;               // `--cat`
    QColor cautionStroke_;             // `--cas`
    QColor critical_;                  // `--cr`
    QColor criticalTint_;              // `--crt`
    QColor criticalStroke_;            // `--crs`
    QColor dangerFill_;                // `--df`. Destructive button fill.
    QColor dangerHover_;               // `--dh`. Destructive button fill, hovered.
    QColor tile_;                      // `--tt`
    QColor tileSecondary_;             // `--tb`
    QColor divider_;                   // `--dv`
    QColor navSelection_;              // `--ns`
    QColor placeholderArtStart_;       // `--p1`
    QColor placeholderArtEnd_;         // `--p2`
    QColor chartDim_;                  // `--chd`
    QColor placeholderCaption_;        // `--pt`
    QColor heroScrimStrong_;           // `--hs1`
    QColor heroScrimSoft_;             // `--hs2`
    QColor sheetSurface_;              // `--ds`. Sheets and menus.
    QColor flyoutSurface_;             // `--fl`. Dialogs.
    QColor criticalBackground_;        // `--crb`. Info bar, critical.
    QColor infoFill_;                  // `--ib`
    QColor infoStroke_;                // `--is`
    QColor mutedFill_;                 // `--bmf`
    QColor controlStrongStroke_;       // `--cst`. Progress track.
    QColor controlElevationStroke_;    // `--ces`. A button's bottom edge.
    QColor cardHoverStroke_;           // `--chs`
    QColor cardHoverShadow_;           // `--chsh`
    QColor textFieldActiveFill_;       // `--tfa`
    QColor placeholderText_;           // `--tps`. Placeholder ink at rest.
    QColor placeholderTextFocused_;    // `--tpt`. Placeholder ink while the field has focus.
    QColor controlFillDisabled_;       // `--ctd`
    QColor controlAltFillSecondary_;   // `--caf2`. Toggle track at rest.
    QColor controlAltFillTertiary_;    // `--caf3`. Toggle track, hovered.
    QColor controlAltFillQuaternary_;  // `--caf4`. Toggle track, pressed.
    QColor controlStrongStrokeDisabled_;  // `--csd`
    QColor accentFillDisabled_;           // `--aad`
    QColor onAccentDisabled_;             // `--oad`
    QColor controlSolidFill_;             // `--csf`. The slider thumb's opaque ring.
    QColor badgeFill_;                    // `--bdf`. Quality badge, muted tone.
    QColor badgePlate_;                   // `--bdp`
    QColor badgeTierText_;                // `--bdt`
    QColor badgeDetailText_;              // `--bdi`
    QColor badgeStroke_;                  // `--bds`
    QColor glowPrimary_;                  // `--glow-a`. Ambient glow behind the shell.
    QColor glowSecondary_;                // `--glow-b`
    QUrl placeholderStripe_;
};

}  // namespace halo::app
