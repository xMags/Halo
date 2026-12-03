#pragma once

#include "theme/Fonts.h"
#include "theme/Palette.h"

#include <QObject>
#include <QtQml/qqmlregistration.h>

class QStyleHints;

namespace halo::app {

/// The app-wide theme state: which scheme the user asked for, which one is
/// in effect, the two palettes and the font families. One exists per app,
/// made in `main` and handed to the root QML item, from where `HaloTheme`
/// carries it down the item tree. GUI thread only.
class ThemeContext final : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    Q_PROPERTY(Choice choice READ choice WRITE setChoice NOTIFY choiceChanged FINAL)
    /// Whether the scheme in effect is the dark one.
    Q_PROPERTY(bool dark READ dark NOTIFY schemeChanged FINAL)

public:
    /// What the user picked. `System` follows the operating system live.
    enum class Choice { System, Light, Dark };
    Q_ENUM(Choice)

    /// `styleHints` must outlive this object (the application owns it).
    ThemeContext(const QStyleHints& styleHints, FontFamilies fonts, QObject* parent = nullptr);

    [[nodiscard]] Choice choice() const noexcept { return choice_; }
    void setChoice(Choice choice);

    [[nodiscard]] ColorScheme scheme() const noexcept { return scheme_; }
    [[nodiscard]] bool dark() const noexcept { return scheme_ == ColorScheme::Dark; }

    /// Never null; owned by this object.
    [[nodiscard]] Palette* palette(ColorScheme scheme) noexcept;
    [[nodiscard]] const FontFamilies& fonts() const noexcept { return fonts_; }

signals:
    void choiceChanged();
    void schemeChanged();

private:
    void resolveScheme();

    const QStyleHints& styleHints_;
    FontFamilies fonts_;
    Palette darkPalette_{ColorScheme::Dark};
    Palette lightPalette_{ColorScheme::Light};
    Choice choice_ = Choice::System;
    ColorScheme scheme_ = ColorScheme::Dark;
};

}  // namespace halo::app
