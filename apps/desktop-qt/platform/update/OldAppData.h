#pragma once

#include <QByteArray>
#include <QStringList>

namespace halo::platform {

/// Where the retired Halo app (1.1.0) kept its things for the person signed
/// in to Windows. It ran as that person even though it was installed for
/// all users.
struct OldAppLocations {
    /// Its own folders (local and roaming app data, named after its bundle
    /// id): settings, sign-in, download index, web view data.
    QStringList dataFolders;
    /// The download folders it chose by itself. They go once they are empty;
    /// what someone else put in them stays.
    QStringList defaultDownloadFolders;
};

/// What the old app left behind on this PC (Windows only; empty elsewhere).
[[nodiscard]] OldAppLocations oldAppLocations();

/// Every file the old app's download index (`downloads-index.json`) lists:
/// for each download its video, the partial file and its segment table, the
/// subtitle and the saved logo and art. Entries whose folder is not an
/// absolute path, or whose names are not plain file names, are skipped, so
/// nothing outside a download's own folder is ever named.
[[nodiscard]] QStringList oldDownloadFiles(const QByteArray& index);

/// The download folders the old app's settings (`downloads-config.json`)
/// name: the chosen folder and every one it used before.
[[nodiscard]] QStringList oldDownloadFolders(const QByteArray& config);

struct OldAppCleanup {
    int filesRemoved = 0;
    /// Files that are there and could not be removed (in use, no access).
    /// The old app's folders are kept then, so a later run finds them again.
    int filesLeft = 0;
};

/// Removes the old app's downloads and data: the files its download indexes
/// list, the folders that held them once they are empty, then its own
/// folders. Running it again finishes what an earlier run could not, and
/// does nothing once everything is gone. Blocking file work: not on the GUI
/// thread.
OldAppCleanup removeOldAppData(const OldAppLocations& locations);

}  // namespace halo::platform
