#include "theme/HaloTheme.h"

namespace halo::app {

namespace {

ColorScheme toColorScheme(HaloTheme::Scheme scheme) {
    return scheme == HaloTheme::Dark ? ColorScheme::Dark : ColorScheme::Light;
}

}  // namespace

HaloTheme::HaloTheme(QObject* parent) : QQuickAttachedPropertyPropagator(parent) {
    initialize();
}

HaloTheme::~HaloTheme() = default;

HaloTheme* HaloTheme::qmlAttachedProperties(QObject* object) {
    // Owned by the item it is attached to.
    return new HaloTheme(object);  // NOLINT(cppcoreguidelines-owning-memory)
}

void HaloTheme::setContext(ThemeContext* context) {
    ownsContext_ = context != nullptr;
    if (context != nullptr) {
        applyContext(context);
        return;
    }
    inheritFrom(qobject_cast<HaloTheme*>(attachedParent()));
}

HaloTheme::Scheme HaloTheme::scheme() const noexcept {
    if (pinnedScheme_) {
        return *pinnedScheme_;
    }
    if (inheritedScheme_) {
        return *inheritedScheme_;
    }
    return context_ && context_->scheme() == ColorScheme::Light ? Light : Dark;
}

void HaloTheme::setScheme(Scheme scheme) {
    if (pinnedScheme_ == scheme) {
        return;
    }
    const Scheme before = this->scheme();
    pinnedScheme_ = scheme;
    if (before != this->scheme()) {
        emit paletteChanged();
    }
    pushToChildren();
}

void HaloTheme::resetScheme() {
    if (!pinnedScheme_) {
        return;
    }
    const Scheme before = scheme();
    pinnedScheme_.reset();
    if (before != scheme()) {
        emit paletteChanged();
    }
    pushToChildren();
}

Palette* HaloTheme::palette() {
    if (context_) {
        return context_->palette(toColorScheme(scheme()));
    }
    if (!fallbackPalette_ || fallbackScheme_ != scheme()) {
        fallbackScheme_ = scheme();
        fallbackPalette_ = std::make_unique<Palette>(toColorScheme(fallbackScheme_));
    }
    return fallbackPalette_.get();
}

QString HaloTheme::sansFamily() const {
    return context_ ? context_->fonts().sans : QString();
}

QString HaloTheme::displayFamily() const {
    return context_ ? context_->fonts().display : QString();
}

QString HaloTheme::monoFamily() const {
    return context_ ? context_->fonts().mono : QString();
}

QString HaloTheme::iconFamily() const {
    return context_ ? context_->fonts().icons : QString();
}

void HaloTheme::attachedParentChange(QQuickAttachedPropertyPropagator* newParent,
                                     QQuickAttachedPropertyPropagator* /*oldParent*/) {
    inheritFrom(qobject_cast<HaloTheme*>(newParent));
}

void HaloTheme::inheritFrom(const HaloTheme* ancestor) {
    if (!ownsContext_) {
        applyContext(ancestor != nullptr ? ancestor->context_.data() : nullptr);
    }
    std::optional<Scheme> scheme;
    if (ancestor != nullptr) {
        scheme = ancestor->pinnedScheme_ ? ancestor->pinnedScheme_ : ancestor->inheritedScheme_;
    }
    applyInheritedScheme(scheme);
}

void HaloTheme::applyContext(ThemeContext* context) {
    if (context_ == context) {
        return;
    }
    if (context_) {
        disconnect(context_, nullptr, this, nullptr);
    }
    context_ = context;
    fallbackPalette_.reset();
    if (context_) {
        connect(context_, &ThemeContext::schemeChanged, this, [this] {
            if (!pinnedScheme_ && !inheritedScheme_) {
                emit paletteChanged();
            }
        });
    }
    emit contextChanged();
    // The palette object itself changed even when the scheme did not.
    emit paletteChanged();
    pushToChildren();
}

void HaloTheme::applyInheritedScheme(std::optional<Scheme> scheme) {
    if (inheritedScheme_ == scheme) {
        return;
    }
    const Scheme before = this->scheme();
    inheritedScheme_ = scheme;
    if (before != this->scheme()) {
        emit paletteChanged();
    }
    pushToChildren();
}

void HaloTheme::pushToChildren() {
    const auto children = attachedChildren();
    for (QQuickAttachedPropertyPropagator* const child : children) {
        if (auto* const theme = qobject_cast<HaloTheme*>(child)) {
            theme->inheritFrom(this);
        }
    }
}

}  // namespace halo::app
