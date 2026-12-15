#pragma once

#include <QString>
#include <QStringList>

namespace halo::platform {

/// Where the window's buttons go and in which order, as the desktop has them.
struct CaptionLayout {
    /// `minimize`, `maximize` and `close`, in the order they are drawn.
    QStringList buttons{QStringLiteral("minimize"), QStringLiteral("maximize"),
                        QStringLiteral("close")};
    /// At the title bar's start (left) instead of its end.
    bool leading = false;

    friend bool operator==(const CaptionLayout&, const CaptionLayout&) = default;
};

/// Reads a GNOME `button-layout` value: the buttons before the colon go at
/// the start, those after it at the end (`close,minimize,maximize:appmenu`).
/// Names other than the three buttons (`appmenu`, `spacer`, `icon`) are
/// skipped. Buttons on both sides are kept together, at the start. A layout
/// naming none of the three gives none: the desktop was set to show none.
[[nodiscard]] CaptionLayout parseCaptionLayout(const QString& buttonLayout);

/// The desktop's layout, read through the settings portal (GNOME's
/// `org.gnome.desktop.wm.preferences button-layout`, which other desktops'
/// portals provide too). The default, three buttons at the end, when no
/// portal answers. Blocks for at most a short timeout; GUI thread, at start-up.
[[nodiscard]] CaptionLayout readCaptionLayout();

}  // namespace halo::platform
