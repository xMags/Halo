#pragma once

#include <QString>

#include <optional>

namespace halo::platform {

/// Where a Linux AppImage runs from, and where the person's own menu entries
/// and icons go.
struct AppImagePlace {
    /// The AppImage file itself (`$APPIMAGE`).
    QString appImage;
    /// Its contents, as the running image mounts them (`$APPDIR`).
    QString appDir;
    /// The person's data folder (`$XDG_DATA_HOME`, else `~/.local/share`).
    QString dataHome;
};

/// The running AppImage, from the environment its runtime sets; none when the
/// app does not run from one (another system, a build folder, a package).
[[nodiscard]] std::optional<AppImagePlace> runningAppImage();

enum class AppImageEntryOutcome {
    /// The menu entry and its icons were written.
    Written,
    /// They already start this AppImage: nothing was touched.
    Current,
    /// Another tool's menu entry already starts this AppImage (AppImage
    /// integration tools write their own): none of ours is added.
    IntegratedElsewhere,
    Failed,
};

/// Puts Halo in the desktop's application menu, starting the AppImage where
/// it is now: `applications/LastProjects.Halo.desktop` and the hicolor icons
/// under `dataHome`, made from the entry and icons inside the image. An
/// AppImage that moved has its entry rewritten at its next start; one that
/// was deleted drops out of the menu (`TryExec`). Files that already hold
/// what would be written are left alone. Blocks on the disk.
[[nodiscard]] AppImageEntryOutcome writeAppImageEntry(const AppImagePlace& place);

/// `path` as one argument of a desktop entry's `Exec` key: quoted, with the
/// characters the specification reserves escaped. Empty when no entry can
/// hold it (a line break).
[[nodiscard]] QString desktopExecArgument(const QString& path);

}  // namespace halo::platform
