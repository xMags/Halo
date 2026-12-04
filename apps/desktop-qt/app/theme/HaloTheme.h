#pragma once

#include "theme/Palette.h"
#include "theme/ThemeContext.h"

#include <QPointer>
#include <QString>
#include <QtQml/qqmlregistration.h>
#include <QtQuickControls2/QQuickAttachedPropertyPropagator>

#include <memory>
#include <optional>

namespace halo::app {

/// The theme as every QML item sees it: `HaloTheme.palette.textPrimary`,
/// `HaloTheme.sansFamily`, `HaloTheme.titleBarHeight`.
///
/// The root item is given the app's `ThemeContext` (`HaloTheme.context`);
/// every item below inherits it. A subtree can pin its own scheme with
/// `HaloTheme.scheme: HaloTheme.Dark`, which is how the player and the
/// sign-in page stay dark in the light theme. GUI thread only.
///
/// Not `final`: the QML engine derives from registered types.
class HaloTheme : public QQuickAttachedPropertyPropagator {
    Q_OBJECT
    QML_ELEMENT
    QML_ATTACHED(HaloTheme)
    QML_UNCREATABLE("Use it as an attached property")

    Q_PROPERTY(
        halo::app::ThemeContext* context READ context WRITE setContext NOTIFY contextChanged FINAL)
    Q_PROPERTY(
        Scheme scheme READ scheme WRITE setScheme RESET resetScheme NOTIFY paletteChanged FINAL)
    Q_PROPERTY(bool dark READ dark NOTIFY paletteChanged FINAL)
    Q_PROPERTY(halo::app::Palette* palette READ palette NOTIFY paletteChanged FINAL)

    Q_PROPERTY(QString sansFamily READ sansFamily NOTIFY contextChanged FINAL)
    Q_PROPERTY(QString displayFamily READ displayFamily NOTIFY contextChanged FINAL)
    Q_PROPERTY(QString monoFamily READ monoFamily NOTIFY contextChanged FINAL)
    /// The system icon font, or empty where icons come from the SVG set.
    Q_PROPERTY(QString iconFamily READ iconFamily NOTIFY contextChanged FINAL)

    // Shared metrics, in device-independent pixels (`tokens.css`, `theme.ts`).
    /// Also reserved by windowed playback: see `player/layout/VideoMargin.h`.
    Q_PROPERTY(int titleBarHeight MEMBER kTitleBarHeight CONSTANT FINAL)
    /// Room kept for the window buttons at the end of the title bar.
    Q_PROPERTY(int captionSlotWidth MEMBER kCaptionSlotWidth CONSTANT FINAL)
    Q_PROPERTY(int navWidth MEMBER kNavWidth CONSTANT FINAL)
    Q_PROPERTY(int navCompactWidth MEMBER kNavCompactWidth CONSTANT FINAL)
    /// Content-column widths at which poster, card, gutter and hero sizes
    /// step up.
    Q_PROPERTY(int breakpointMedium MEMBER kBreakpointMedium CONSTANT FINAL)
    Q_PROPERTY(int breakpointWide MEMBER kBreakpointWide CONSTANT FINAL)
    Q_PROPERTY(int settingsPageWidth MEMBER kSettingsPageWidth CONSTANT FINAL)
    Q_PROPERTY(int settingsFormWidth MEMBER kSettingsFormWidth CONSTANT FINAL)
    Q_PROPERTY(int settingsRailWidth MEMBER kSettingsRailWidth CONSTANT FINAL)
    Q_PROPERTY(int settingsColumnGap MEMBER kSettingsColumnGap CONSTANT FINAL)
    Q_PROPERTY(int settingsFormGap MEMBER kSettingsFormGap CONSTANT FINAL)

public:
    enum Scheme { Dark, Light };
    Q_ENUM(Scheme)

    static constexpr int kTitleBarHeight = 32;
    static constexpr int kCaptionSlotWidth = 138;
    static constexpr int kNavWidth = 224;
    static constexpr int kNavCompactWidth = 80;
    static constexpr int kBreakpointMedium = 1100;
    static constexpr int kBreakpointWide = 1500;
    static constexpr int kSettingsPageWidth = 1016;
    static constexpr int kSettingsFormWidth = 1000;
    static constexpr int kSettingsRailWidth = 260;
    static constexpr int kSettingsColumnGap = 44;
    static constexpr int kSettingsFormGap = 52;

    explicit HaloTheme(QObject* parent = nullptr);
    ~HaloTheme() override;

    static HaloTheme* qmlAttachedProperties(QObject* object);

    [[nodiscard]] ThemeContext* context() const noexcept { return context_; }
    void setContext(ThemeContext* context);

    [[nodiscard]] Scheme scheme() const noexcept;
    void setScheme(Scheme scheme);
    void resetScheme();

    [[nodiscard]] bool dark() const noexcept { return scheme() == Dark; }
    [[nodiscard]] Palette* palette();

    [[nodiscard]] QString sansFamily() const;
    [[nodiscard]] QString displayFamily() const;
    [[nodiscard]] QString monoFamily() const;
    [[nodiscard]] QString iconFamily() const;

signals:
    void contextChanged();
    void paletteChanged();

protected:
    void attachedParentChange(QQuickAttachedPropertyPropagator* newParent,
                              QQuickAttachedPropertyPropagator* oldParent) override;

private:
    /// Takes the context and pinned scheme from the nearest themed ancestor,
    /// unless this item set its own.
    void inheritFrom(const HaloTheme* ancestor);
    void applyContext(ThemeContext* context);
    void applyInheritedScheme(std::optional<Scheme> scheme);
    void pushToChildren();

    QPointer<ThemeContext> context_;
    bool ownsContext_ = false;
    /// Set on this item in QML.
    std::optional<Scheme> pinnedScheme_;
    /// Pinned by an ancestor.
    std::optional<Scheme> inheritedScheme_;
    /// Only for an item that is asked for colours before any context reached
    /// it, so a binding never reads a null palette.
    std::unique_ptr<Palette> fallbackPalette_;
    Scheme fallbackScheme_ = Dark;
};

}  // namespace halo::app
