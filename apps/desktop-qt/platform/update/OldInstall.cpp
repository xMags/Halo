#include "update/OldInstall.h"

#include <QDir>

namespace halo::platform {

std::optional<OldInstall> oldInstallFrom(const UninstallEntry& entry) {
    if (entry.displayName != QLatin1StringView("Halo") ||
        entry.mainBinaryName.compare(QLatin1StringView("halo-desktop.exe"), Qt::CaseInsensitive) !=
            0) {
        return std::nullopt;
    }
    QString uninstaller = entry.uninstallString.trimmed();
    if (uninstaller.size() >= 2 && uninstaller.startsWith(u'"') && uninstaller.endsWith(u'"')) {
        uninstaller = uninstaller.mid(1, uninstaller.size() - 2);
    }
    // Only a plain program path is started: an entry with arguments, or a
    // relative path, is not the old installer's own.
    if (uninstaller.contains(u'"') || QDir::isRelativePath(uninstaller) ||
        !uninstaller.endsWith(QLatin1StringView(".exe"), Qt::CaseInsensitive)) {
        return std::nullopt;
    }
    return OldInstall{entry.displayVersion.trimmed(), QDir::cleanPath(uninstaller)};
}

}  // namespace halo::platform
