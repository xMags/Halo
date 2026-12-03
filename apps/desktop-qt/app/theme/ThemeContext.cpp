#include "theme/ThemeContext.h"

#include <QStyleHints>

#include <utility>

namespace halo::app {

ThemeContext::ThemeContext(const QStyleHints& styleHints, FontFamilies fonts, QObject* parent)
    : QObject(parent), styleHints_(styleHints), fonts_(std::move(fonts)) {
    connect(&styleHints_, &QStyleHints::colorSchemeChanged, this, &ThemeContext::resolveScheme);
    resolveScheme();
}

void ThemeContext::setChoice(Choice choice) {
    if (choice_ == choice) {
        return;
    }
    choice_ = choice;
    emit choiceChanged();
    resolveScheme();
}

Palette* ThemeContext::palette(ColorScheme scheme) noexcept {
    return scheme == ColorScheme::Dark ? &darkPalette_ : &lightPalette_;
}

void ThemeContext::resolveScheme() {
    ColorScheme resolved = ColorScheme::Dark;
    switch (choice_) {
    case Choice::Light:
        resolved = ColorScheme::Light;
        break;
    case Choice::Dark:
        break;
    case Choice::System:
        // A system that states no preference gets dark, the app's own default.
        if (styleHints_.colorScheme() == Qt::ColorScheme::Light) {
            resolved = ColorScheme::Light;
        }
        break;
    }
    if (scheme_ == resolved) {
        return;
    }
    scheme_ = resolved;
    emit schemeChanged();
}

}  // namespace halo::app
