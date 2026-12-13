#include "update/OldAppData.h"
#include "update/OldInstall.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <qt_windows.h>

#include <shellapi.h>
#include <shlobj.h>

namespace halo::platform {

namespace {

/// A known folder of the person signed in, or empty when Windows has none.
QString knownFolder(const KNOWNFOLDERID& id) {
    PWSTR raw = nullptr;
    QString path;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &raw)) && raw != nullptr) {
        path = QDir::fromNativeSeparators(QString::fromWCharArray(raw));
    }
    CoTaskMemFree(raw);
    return path;
}

}  // namespace

OldAppLocations oldAppLocations() {
    // The old app's bundle id named its folders in local and roaming app
    // data; its downloads went to Videos\Halo, or to Halo Downloads in the
    // profile when there was no Videos folder.
    const QString bundle = QStringLiteral("moe.ditto.halo.desktop");
    OldAppLocations locations;
    for (const KNOWNFOLDERID* id : {&FOLDERID_LocalAppData, &FOLDERID_RoamingAppData}) {
        const QString base = knownFolder(*id);
        if (!base.isEmpty()) {
            locations.dataFolders << QDir(base).filePath(bundle);
        }
    }
    if (const QString videos = knownFolder(FOLDERID_Videos); !videos.isEmpty()) {
        locations.defaultDownloadFolders << QDir(videos).filePath(QStringLiteral("Halo"));
    }
    if (const QString profile = knownFolder(FOLDERID_Profile); !profile.isEmpty()) {
        locations.defaultDownloadFolders
            << QDir(profile).filePath(QStringLiteral("Halo Downloads"));
    }
    return locations;
}

std::optional<OldInstall> findOldInstall() {
    // The old installer registered itself for all users, in the 64-bit view.
    const QSettings key(
        QStringLiteral(
            R"(HKEY_LOCAL_MACHINE\Software\Microsoft\Windows\CurrentVersion\Uninstall\Halo)"),
        QSettings::Registry64Format);
    const UninstallEntry entry{
        key.value(QStringLiteral("DisplayName")).toString(),
        key.value(QStringLiteral("DisplayVersion")).toString(),
        key.value(QStringLiteral("MainBinaryName")).toString(),
        key.value(QStringLiteral("UninstallString")).toString(),
    };
    std::optional<OldInstall> install = oldInstallFrom(entry);
    if (!install.has_value() || !QFileInfo(install->uninstaller).isFile()) {
        return std::nullopt;
    }
    return install;
}

core::Result<void> startUninstaller(const OldInstall& install) {
    const std::wstring file = QDir::toNativeSeparators(install.uninstaller).toStdWString();
    SHELLEXECUTEINFOW request{};
    request.cbSize = sizeof(request);
    // "open" lets Windows ask for the administrator rights the uninstaller's
    // own manifest requires.
    request.lpVerb = L"open";
    request.lpFile = file.c_str();
    request.nShow = SW_SHOWNORMAL;
    request.fMask = SEE_MASK_NOASYNC;
    if (ShellExecuteExW(&request) == FALSE) {
        const DWORD code = GetLastError();
        if (code == ERROR_CANCELLED) {
            return std::unexpected(core::Error{core::ErrorKind::Cancelled,
                                               QStringLiteral("the person declined to uninstall")});
        }
        return std::unexpected(core::Error{
            core::ErrorKind::Storage,
            QStringLiteral("starting the old uninstaller failed (error %1)").arg(code)});
    }
    return {};
}

}  // namespace halo::platform
