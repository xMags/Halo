#pragma once

#include "error/Error.h"

#include <QString>

#include <optional>

namespace halo::platform {

/// An entry of Windows' list of installed programs, as far as this reads it.
struct UninstallEntry {
    QString displayName;
    QString displayVersion;
    QString mainBinaryName;
    QString uninstallString;
};

/// The retired Halo desktop app (1.1.0 and before), installed for all users
/// by its own installer. This app does not replace it in place: the two are
/// different programs installed in different places.
struct OldInstall {
    QString version;
    /// The old app's uninstaller, an absolute path.
    QString uninstaller;
};

/// The old app, when `entry` is its uninstall entry: named "Halo", with the
/// retired app's program (`halo-desktop.exe`) and an uninstaller given as an
/// absolute path to an `.exe` (quoted or not).
[[nodiscard]] std::optional<OldInstall> oldInstallFrom(const UninstallEntry& entry);

/// The old app, when it is installed on this PC (Windows only).
[[nodiscard]] std::optional<OldInstall> findOldInstall();

/// Starts the old app's uninstaller. It asks Windows for administrator
/// rights itself; the person may refuse.
[[nodiscard]] core::Result<void> startUninstaller(const OldInstall& install);

}  // namespace halo::platform
